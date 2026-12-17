#include "rtx/pass/bloom/dusklight_bloom.h"
#include "rtx/utility/color.slangh"

layout(binding = DUSKLIGHT_BLOOM_INPUT)
Sampler2D<float4> Source;
layout(binding = DUSKLIGHT_BLOOM_OUTPUT)
RWTexture2D<float4> Destination;
layout(push_constant)
ConstantBuffer<DusklightBloomArgs> cb;

float4 unpackColor(uint rgba) {
  return float4(rgba >> 24, (rgba >> 16) & 255u, (rgba >> 8) & 255u, rgba & 255u) / 255.0;
}

float3 ring(float2 uv) {
  // Classic uses a centre tap and seven offsets, Dusk eight offsets.
  // Keep the GX gain and clipping even when the sum exceeds one.
  float3 sum = 0;
  [unroll]
  for (int i = 0; i < 8; ++i) {
    const float angle = (cb.dusk != 0 ? i * 0x2000 : i * 0x2492) * (6.28318530718 / 65536.0);
    const float2 offset = cb.dusk == 0 && i == 7 ? float2(0.0) : float2(cos(angle), sin(angle));
    sum += Source.SampleLevel(uv + offset * cb.radius, 0).rgb;
  }
  return saturate(sum * cb.gain);
}

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint2 p : SV_DispatchThreadID) {
  if (any(p >= cb.outputSize))
    return;

  const float2 uv = (float2(p) + 0.5) / float2(cb.outputSize);
  if (cb.operation == kBloomCompose) {
    const float4 scene = Destination[p];
    const float4 mono = unpackColor(cb.monoRGBA);
    const float3 c = linearToGamma(saturate(scene.rgb));
    float3 result = lerp(c, c.rrr * mono.rgb, mono.a);
    if (cb.glow != 0) {
      const float4 blend = unpackColor(cb.blendRGBA);
      const float3 glow = Source.SampleLevel(uv, 0).rgb * blend.rgb;
      const float3 factor = cb.softBlend != 0 ? 1.0 - result : float3(1.0);
      result = result * blend.a + glow * factor;
    }
    Destination[p] = float4(gammaToLinear(saturate(result)), scene.a);
    return;
  }

  float3 rgb;
  if (cb.operation == kBloomRing || cb.operation == kBloomClassicMix) {
    rgb = ring(uv);
    if (cb.operation == kBloomClassicMix)
      rgb = lerp(Destination[p].rgb, rgb, cb.weight);
  } else {
    rgb = Source.SampleLevel(uv, 0).rgb;
    if (cb.operation == kBloomDuskAdd)
      rgb = saturate(Destination[p].rgb + rgb * cb.weight);
  }
  Destination[p] = float4(rgb, 1.0);
}
