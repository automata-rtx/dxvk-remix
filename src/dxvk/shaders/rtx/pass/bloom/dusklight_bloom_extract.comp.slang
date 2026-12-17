#include "rtx/pass/bloom/dusklight_bloom.h"
#include "rtx/utility/color.slangh"

layout(binding = DUSKLIGHT_BLOOM_INPUT)
Texture2D<float4> Scene;
layout(binding = DUSKLIGHT_BLOOM_OUTPUT)
RWTexture2D<float4> Seed;
layout(push_constant)
ConstantBuffer<DusklightBloomExtractArgs> cb;

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 p : SV_DispatchThreadID) {
  if (any(p >= cb.seedSize))
    return;

  // Integrate a seed texel's footprint in display values. A single bilinear
  // lookup would miss most source pixels at 4K and make the glow crawl.
  const float2 stepSize = float2(cb.sourceSize) / float2(cb.seedSize);
  const float2 lo = float2(p) * stepSize;
  const float2 hi = float2(p + 1) * stepSize;
  const uint2 end = min(uint2(ceil(hi)), cb.sourceSize);
  float3 c = 0;
  for (uint y = uint(lo.y); y < end.y; ++y) {
    const float wy = min(y + 1.0, hi.y) - max(float(y), lo.y);
    for (uint x = uint(lo.x); x < end.x; ++x) {
      const float wx = min(x + 1.0, hi.x) - max(float(x), lo.x);
      const float3 rgb = Scene[uint2(x, y)].rgb;
      if (!any(isnan(rgb)) && !any(isinf(rgb)))
        c += linearToGamma(saturate(rgb)) * (wx * wy);
    }
  }
  c /= stepSize.x * stepSize.y;

  // GX averages R and G, then averages that result with B. The mono
  // overlay affects only the live destination, never this capture.
  const float weight = saturate(dot(c, float3(0.25, 0.25, 0.5)) - cb.threshold);
  Seed[p] = float4(c * weight, 1.0);
}
