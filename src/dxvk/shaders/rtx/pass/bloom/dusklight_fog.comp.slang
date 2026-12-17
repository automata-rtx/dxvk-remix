#include "rtx/pass/bloom/dusklight_fog.h"
#include "rtx/utility/color.slangh"

layout(binding = DUSKLIGHT_FOG_MASK)
Sampler2D<float4> Mask;
layout(binding = DUSKLIGHT_FOG_SCENE)
RWTexture2D<float4> Scene;
layout(binding = DUSKLIGHT_FOG_MOTION)
Texture2D<float2> Motion;
layout(binding = DUSKLIGHT_FOG_PREVIOUS)
Sampler2D<float4> Previous;
layout(rgba8, binding = DUSKLIGHT_FOG_NEXT)
RWTexture2D<float4> Next;
layout(push_constant)
ConstantBuffer<DusklightFogArgs> cb;

float4 resolveFog(float2 uv) {
  // Match temporal_aa::OutputToInput. The projected image moves by +jitter in
  // render pixels. History, unlike the current mask, is already on the output grid.
  const float2 invInput = 1.0 / float2(cb.inputSize);
  const float2 sampleUV = uv + cb.jitter * invInput;
  const float4 current = Mask.SampleLevel(sampleUV, 0);
  if (cb.historyValid == 0)
    return current;

  const int2 pixel = clamp(int2(floor(sampleUV * float2(cb.inputSize))), int2(0), int2(cb.inputSize) - 1);
  const float2 motion = Motion[pixel];
  const float2 previousUV = uv + motion * invInput;
  if (!all(previousUV >= 0.0 && previousUV < 1.0))
    return current;

  // Only let history soften an edge still present in this neighbourhood.
  // Centre the bounds on the nearest hit, not the jitter-dependent bilinear
  // footprint, which can alternate between crossing and missing a silhouette.
  const float2 centre = (float2(pixel) + 0.5) * invInput;
  float4 lo = current;
  float4 hi = current;
  const int2 offsets[5] = { int2(0), int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1) };
  [unroll]
  for (int i = 0; i < 5; ++i) {
    const float4 tap = Mask.SampleLevel(centre + float2(offsets[i]) * invInput, 0);
    lo = min(lo, tap);
    hi = max(hi, tap);
  }
  if (all(hi == lo))
    return current;

  // A single motion vector can follow the wrong side of a moving edge. Reduce
  // reliance on old coverage when it disagrees during motion or disocclusion.
  const float4 history = clamp(Previous.SampleLevel(previousUV, 0), lo, hi);
  const float speed = length(motion * invInput * float2(cb.outputSize));
  const float rejection = saturate(speed * 0.5) * saturate(abs(history.a - current.a) * 2.0);
  return lerp(current, history, 0.875 * (1.0 - rejection));
}

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint2 p : SV_DispatchThreadID) {
  if (any(p >= cb.outputSize))
    return;

  // Keep the premultiplied display RGB and coverage together. Never feed
  // the scene colour, game bloom, or raster HUD back into the fog history.
  const float4 fog = resolveFog((float2(p) + 0.5) / float2(cb.outputSize));
  if (cb.temporal != 0)
    Next[p] = fog;
  if (fog.a > 0.0) {
    const float4 scene = Scene[p];
    const float3 c = linearToGamma(saturate(scene.rgb));
    Scene[p] = float4(gammaToLinear(saturate(c * (1.0 - fog.a) + fog.rgb)), scene.a);
  }
}
