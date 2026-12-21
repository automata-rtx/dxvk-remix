#include "dusklight_atmosphere.slangh"

struct AtmosphereProbeArgs
{
  float4 top;
  float4 bottom;
  float4 shadow;
  float4 sun;
  float4 moon;
  float4 weather;
  float4 controls;
  float4 layoutInfo;
};

layout(push_constant) ConstantBuffer<AtmosphereProbeArgs> cb;
layout(rgba16f, binding = 0) RWTexture2DArray<float4> result;
layout(binding = 1) Sampler2D<float4> viewTexture;
layout(binding = 2) Sampler2D<float4> cloudTexture;

float3 cubeDirection(uint face, float2 uv)
{
  float2 p = 2.0 * uv - 1.0;
  if (face == 0) { return float3(1, -p.y, -p.x); }
  if (face == 1) { return float3(-1, -p.y, p.x); }
  if (face == 2) { return float3(p.x, 1, p.y); }
  if (face == 3) { return float3(p.x, -1, -p.y); }
  if (face == 4) { return float3(p.x, -p.y, 1); }
  return float3(-p.x, -p.y, -1);
}

#include "dusklight_cloud_noise.slangh"

// World-space projected layer. Round the projection near the horizon and
// fade high frequencies there so camera movement cannot alias the cloud edge.
float cloudBank(float2 p, float y)
{
  float total = 0;
  float weight = 0.52;
  [unroll]
  for (int i = 0; i < 5; ++i)
  {
    float detail = saturate(y * 8.0 + 3.0 - i);
    total += weight * lerp(0.5, cloudNoise(p), detail);
    p = float2(p.x * 1.65 + p.y * 1.28, p.y * 1.65 - p.x * 1.28) + 13.71;
    weight *= 0.49;
  }
  return total;
}

// The stage model has two low cloud strips, each with its own scroll.
// Tile horizontally so wrapping a game transform or the longitude is seamless.
float stripNoise(float2 pos, float period)
{
  float2 i = floor(pos);
  float2 t = frac(pos);
  t *= t * (3.0 - 2.0 * t);
  float x = i.x - floor(i.x / period) * period;
  float next = x + 1.0 >= period ? 0.0 : x + 1.0;
  return lerp(lerp(cloudHash(float2(x, i.y)), cloudHash(float2(next, i.y)), t.x),
              lerp(cloudHash(float2(x, i.y + 1)), cloudHash(float2(next, i.y + 1)), t.x), t.y);
}

float horizonStrip(float u, float height, float scroll, float repeats)
{
  float2 p = float2((u * repeats + scroll) * 8, 2.6 * height + repeats);
  float shape = stripNoise(p, 8) * 0.55 + stripNoise(p * 2, 16) * 0.30 + stripNoise(p * 4, 32) * 0.15;
  return smoothstep(0.20, 0.66, shape + 0.22 - 0.56 * height) * (1.0 - smoothstep(0.75, 1.0, height));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 p : SV_DispatchThreadID)
{
  float3 d = normalize(cubeDirection(p.z, (float2(p.xy) + 0.5) / 512.0));
  float2 uv = atmoViewUv(d);
  uv.y = clamp(uv.y, 0.5 / 128.0, 1.0 - 0.5 / 128.0);
  float3 sky = viewTexture.SampleLevel(uv, 0).rgb;
  float coverage = 0.0;
  float day = smoothstep(-0.15, 0.1, cb.sun.y);
  if (cb.layoutInfo.x > 0 && cb.weather.x > 0 && cb.controls.z > 0)
  {
    float slope = d.y / max(length(d.xz), 0.001) + cb.layoutInfo.y / 15075.0;
    if (slope > -0.05 && slope < 0.265)
    {
      float high = horizonStrip(uv.x, slope / 0.265, cb.weather.y, 6);
      float low = horizonStrip(uv.x, slope / 0.149, cb.weather.z, 9);
      float gain = saturate(cb.top.a * cb.controls.z) * smoothstep(-0.05, 0.035, slope);
      coverage = 1.0 - (1.0 - gain * high) * (1.0 - gain * low);
      float3 ink = lerp(cb.shadow.rgb, cb.bottom.rgb, 0.45 + 0.55 * high);
      sky = lerp(sky, pow(ink, 2.2) + sky * 0.08, coverage);
    }
  }
  if (cb.layoutInfo.z > 0)
  {
    float latitude = asin(clamp(d.y, -1.0, 1.0));
    float2 cloudUv = float2(uv.x, clamp(0.5 + latitude / AtmoPi, 0.5 / 512.0, 1.0 - 0.5 / 512.0));
    float4 bank = cloudTexture.SampleLevel(cloudUv, 0);
    float opacity = saturate(bank.a * cb.controls.z);
    coverage = lerp(coverage, 1.0, opacity);
    float glow = day * pow(saturate(dot(d, cb.sun.xyz)), 14.0) * (1.0 - cb.controls.w);
    float3 tint = bank.rgb / max(bank.a, 1e-5);
    sky = lerp(sky, tint + sky * (0.08 + glow * 0.55 * (1.0 - bank.a)), opacity);
  }
  else if (cb.layoutInfo.x == 0 && d.y > -0.03 && cb.controls.z > 0 && (cb.weather.x > 0 || cb.top.a > 0))
  {
    float2 pos = d.xz / sqrt(0.028 + max(0.0, d.y) * max(0.0, d.y));
    float2 coord = pos * float2(1.85, 2.3) - cb.weather.yz + float2(5.85, 19.72);
    float density = cloudBank(coord, d.y);
    // The fair-weather cloud colour is nearly opaque even when the game
    // places just six clouds. Let their count control high sky coverage.
    float fair = 1.0 - smoothstep(0.1, 0.6, cb.weather.x);
    float threshold = 0.595 - cb.weather.x * 0.35 - cb.top.a * 0.045
      + fair * (0.10 * smoothstep(0.04, 0.42, d.y) - 0.025);
    coverage = smoothstep(threshold - 0.072, threshold + 0.15, density);
    coverage *= smoothstep(-0.03, 0.085, d.y) * saturate(cb.top.a + cb.weather.x + 0.20) * (1.0 - 0.20 * fair);
    coverage = saturate(coverage * cb.controls.z);
    float depth = saturate((density - threshold) * 3.0);
    float rim = saturate(0.5 + 3.0 * (density - cloudNoise(coord + cb.sun.xz * 0.09)));
    float3 ink = lerp(cb.shadow.rgb, cb.bottom.rgb, 0.7 - depth * 0.55);
    ink = lerp(ink, cb.top.rgb, rim * (1.0 - depth * 0.7));
    float3 cloud = pow(ink, 2.2) * (0.65 + rim * 0.48);
    float glow = day * pow(saturate(dot(d, cb.sun.xyz)), 14.0) * (1.0 - cb.controls.w);
    cloud += sky * (0.12 + 0.58 * glow * (1.0 - depth));
    sky = lerp(sky, cloud, coverage);
  }
  // Alpha masks the camera-only discs. Keep direct light out of ray misses.
  result[p] = float4(sky * cb.controls.y, 1.0 - coverage);
}
