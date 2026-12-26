#include "rtx/pass/bloom/dusklight_eye.h"

layout(binding = DUSK_EYE_SAMPLES)
RWByteAddressBuffer Eyes;
layout(binding = DUSK_EYE_COLOR)
RWTexture2D<float4> Scene;
layout(push_constant)
ConstantBuffer<DusklightEyeArgs> cb;

groupshared float4 stats[128];
groupshared float fill;
// A ray footprint gives axes of a filtering ellipse, not screen-space
// UV derivatives. Fit the local UV plane from visible hits around the dot.
struct PlaneSums {
  float4 xyuv;
  float4 moments;
  float4 crossTerms;
};
groupshared PlaneSums sums[128];
groupshared float2 du, dv;

float2 unpackPair(uint bits) {
  return float2(f16tof32(bits & 65535), f16tof32(bits >> 16));
}

// Disjoint output rectangles, including at fractional upscaling ratios.
int2 boundary(float2 p, float2 scale) {
  return clamp(int2(ceil((p - cb.jitter) * scale - 0.5)), int2(0), int2(cb.outputSize));
}

// One group owns an entire visible eye. Measure a localized HDR peak after
// reconstruction, before any fallback, game bloom, fog or display transform.
[shader("compute")]
[numthreads(128, 1, 1)]
void main(uint lane : SV_GroupIndex, uint3 group : SV_GroupID) {
  const uint base = cb.base + group.x * DUSK_EYE_STRIDE;
  const uint count = Eyes.Load(base);
  if (count < 12 || count > DUSK_EYE_CAPACITY) {
    if (lane == 0) Eyes.Store2(base + 4, uint2(0));
    return;
  }

  float2 scale = float2(cb.outputSize) / float2(cb.inputSize);
  float4 local = 0;
  PlaneSums fit;
  fit.xyuv = fit.moments = fit.crossTerms = 0;
  uint first = Eyes.Load(base + 16);
  float2 origin = float2(first & 65535u, first >> 16);
  for (uint i = lane; i < count; i += 128) {
    uint2 hit = Eyes.Load2(base + 16 + i * 8);
    uint packedXY = hit.x;
    float2 p = float2(packedXY & 65535u, packedXY >> 16);
    int2 lo = boundary(p, scale), hi = boundary(p + 1, scale);
    float peak = 0;
    for (int y = lo.y; y < hi.y; ++y)
      for (int x = lo.x; x < hi.x; ++x)
        peak = max(peak, dot(Scene[int2(x,y)].rgb, float3(.2126, .7152, .0722)));
    local.xy += float2(peak, peak * peak);
    local.z = max(local.z, peak);
    // A small glint over the dark iris can be dimmer than the sclera.
    float2 uv = unpackPair(hit.y);
    float2 iris = (uv - .5) / float2(.274,.338);
    float2 d = uv - float2(.410,.434);
    if (dot(d,d) < .0064) {
      float2 t = p - origin;
      fit.xyuv += float4(t,d);
      fit.moments += float4(t.x*t.x, t.x*t.y, t.y*t.y, 1);
      fit.crossTerms += float4(t.x*d, t.y*d);
    }
    if (dot(iris,iris) < .73) local.w = max(local.w,peak);
  }
  stats[lane] = local;
  sums[lane] = fit;
  GroupMemoryBarrierWithGroupSync();
  for (uint stride = 64; stride > 0; stride >>= 1) {
    if (lane < stride) {
      sums[lane].xyuv += sums[lane + stride].xyuv;
      sums[lane].moments += sums[lane + stride].moments;
      sums[lane].crossTerms += sums[lane + stride].crossTerms;
      float4 a = stats[lane], b = stats[lane + stride];
      stats[lane] = float4(a.xy + b.xy, max(a.zw,b.zw));
    }
    GroupMemoryBarrierWithGroupSync();
  }
  if (lane == 0) {
    PlaneSums total = sums[0];
    float4 avg = total.xyuv / max(1.0, total.moments.w);
    float3 cov = total.moments.xyz - total.xyuv.xxy * avg.xyy;
    float4 rhs = total.crossTerms - total.xyuv.xxyy * avg.zwzw;
    float det = cov.x * cov.z - cov.y * cov.y;
    du = dv = 0;
    if (total.moments.w >= 5 && det > .01) {
      du = (cov.z * rhs.xy - cov.y * rhs.zw) / det;
      dv = (cov.x * rhs.zw - cov.y * rhs.xy) / det;
    }
    const float mean = stats[0].x / count;
    const float sigma = sqrt(max(0.0, stats[0].y / count - mean * mean));
    // A broad bright sclera is not by itself a catchlight.
    const float contrast = (stats[0].z - mean - 1.8 * sigma) / (0.06 + mean);
    const float irisPeak = (stats[0].w - mean) / (0.055 + mean);
    const float signal = max(smoothstep(.4, 1.24, contrast), smoothstep(.32, .93, irisPeak));
    const float target = (1 - signal) * smoothstep(12.0, 80.0, float(count));
    const float previous = asfloat(Eyes.Load(base + 4));
    // Yield to a real reflection immediately. Ease the fallback back in.
    // Hold through short gaps in stochastic light sampling.
    uint hold = signal > .7 ? 10u : Eyes.Load(base + 8);
    fill = hold != 0 ? 0.0 : min(target, previous + 0.10);
    Eyes.Store(base + 8, hold > 0 ? hold - 1 : 0);
    Eyes.Store(base + 4, asuint(fill));
  }
  AllMemoryBarrierWithGroupSync();
  if (fill <= 0) return;
  for (uint i = lane; i < count; i += 128) {
    uint2 sample = Eyes.Load2(base + 16 + i * 8);
    float2 uv = unpackPair(sample.y) - float2(.410,.434);
    if (dot(uv,uv) > .01) continue;
    float2 p = float2(sample.x & 65535u, sample.x >> 16);
    int2 lo = boundary(p, scale), hi = boundary(p + 1, scale);
    for (int y = lo.y; y < hi.y; ++y)
      for (int x = lo.x; x < hi.x; ++x) {
        const int2 q = int2(x,y);
        const float2 delta = (float2(q) + .5) / scale + cb.jitter - (p + .5);
        const float2 d = uv + delta.x * du + delta.y * dv;
        float r = length(float2(dot(d,float2(.92,-.392))/.040, dot(d,float2(.392,.92))/.033));
        float mask = (1 - smoothstep(.42, 1.21, r)) * (1 - .25*saturate(r));
        if (mask > 0) {
          float4 scene = Scene[q];
          scene.rgb += float3(.92,.96,1) * (mask * fill * cb.strength);
          Scene[q] = scene;
        }
      }
  }
}
