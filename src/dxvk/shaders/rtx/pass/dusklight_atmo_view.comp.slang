#include "dusklight_atmosphere.slangh"

struct AtmosphereViewArgs
{
  float4 sky;
  float4 inner;
  float4 outer;
  float4 sun;
  float4 controls;
  float4 layoutInfo;
};

layout(push_constant) ConstantBuffer<AtmosphereViewArgs> cb;
layout(rgba16f, binding = 0) RWTexture2D<float4> result;
layout(binding = 1) Texture2D<float4> trans;
layout(binding = 2) SamplerState linearClamp;
layout(binding = 3) Texture2D<float4> multi;

float3 paletteToLinear(float3 c)
{
  return lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c));
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint2 p : SV_DispatchThreadID)
{
  float3 dir = atmoViewDir((float2(p) + 0.5) / float2(256, 128));
  bool twilight = cb.controls.w > 0;
  // A soft atmospheric source in Twilight has no matching world light or disc.
  float3 sun = twilight ? normalize(float3(0.35, 0.65, 0.6)) : cb.sun.xyz;
  float3 rgb = atmoSky(dir, sun, paletteToLinear(cb.sky.rgb),
    float4(paletteToLinear(cb.inner.rgb), cb.inner.a), float4(paletteToLinear(cb.outer.rgb), cb.outer.a),
    twilight ? lerp(0.85, 1.0, cb.controls.x) : cb.controls.x,
    twilight && cb.layoutInfo.x > 0, cb.layoutInfo.y, cb.layoutInfo.w, trans, multi, linearClamp);
  if (twilight)
  {
    rgb = lerp(rgb, min(rgb, 1.0), 0.85);
  }
  result[p] = float4(max(rgb, 0.0), 1.0);
}
