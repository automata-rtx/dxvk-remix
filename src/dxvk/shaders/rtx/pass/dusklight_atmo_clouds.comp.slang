#include "dusklight_cloud_noise.slangh"

layout(rgba16f, binding = 0) RWTexture2D<float4> result;
layout(binding = 1) ByteAddressBuffer packet;

// DusklightSkyClouds is little endian. Each tile rejects distant cards
// once, then walks the surviving bits in the game's blend order.
groupshared uint candidates[19]; // at most 600 including reflected cards

float3 direction(float2 pixel)
{
  float2 angle = (pixel - float2(512, 256)) * (3.14159265 / 512.0);
  return float3(sin(angle.x) * cos(angle.y), sin(angle.y), cos(angle.x) * cos(angle.y));
}

bool overlapsTile(uint base, float3 center)
{
  float3 a = normalize(asfloat(packet.Load3(base)));
  float3 b = normalize(asfloat(packet.Load3(base + 12)));
  float3 c = normalize(asfloat(packet.Load3(base + 24)));
  float3 d = normalize(asfloat(packet.Load3(base + 36)));
  float3 axis = a + b + c + d;
  if (dot(axis, axis) < 1e-8) return true;
  axis = normalize(axis);
  float edge = min(min(dot(axis,a), dot(axis,b)), min(dot(axis,c), dot(axis,d)));
  // Max angular distance from tile center is sqrt(2)*3.5*pi/512.
  return edge <= 0 || dot(center,axis) >= edge - 0.031;
}

bool projectTriangle(float3 ray, float3 a, float3 b, float3 c, out float3 weights)
{
  float3 bc = cross(b,c);
  float det = dot(a,bc);
  float3 w = float3(dot(ray,bc), dot(ray,cross(c,a)), dot(ray,cross(a,b))) * sign(det);
  float sum = w.x + w.y + w.z;
  weights = w / max(sum, 1e-10);
  return abs(det) > 1e-9 && sum > 1e-9 && all(w >= -1e-6 * sum);
}

float maskAt(uint layer, int2 p)
{
  p = clamp(p, int2(0,0), int2(63,31));
  uint offset = 8 + layer * 2048 + p.y * 64 + p.x;
  return float((packet.Load(offset & ~3u) >> ((offset & 3u) * 8)) & 255u) / 255.0;
}

float maskBilinear(uint layer, float2 uv)
{
  float2 p = uv * float2(64,32) * (255.0 / 256.0) - 0.5;
  int2 i = int2(floor(p));
  float2 f = frac(p);
  return lerp(lerp(maskAt(layer,i), maskAt(layer,i + int2(1,0)), f.x),
              lerp(maskAt(layer,i + int2(0,1)), maskAt(layer,i + int2(1,1)), f.x), f.y);
}

void blendCard(uint index, float3 ray, inout float4 accum)
{
  uint base = 6152 + index * 68;
  float3 a = asfloat(packet.Load3(base));
  float3 b = asfloat(packet.Load3(base + 12));
  float3 c = asfloat(packet.Load3(base + 24));
  float3 d = asfloat(packet.Load3(base + 36));
  float3 w;
  float2 uv;
  // Packet is in UV order 00 10 01 11, GX uses diagonal 00 -> 11.
  if (projectTriangle(ray,a,b,d,w)) uv = float2(w.y + w.z, w.z);
  else if (projectTriangle(ray,a,d,c,w)) uv = float2(w.y, w.y + w.z);
  else return;

  uint layer = packet.Load(base + 64);
  float4 color = asfloat(packet.Load4(base + 48));
  float alpha = maskBilinear(layer, uv) * color.a;
  if (alpha <= 4.0 / 255.0) return;

  // Advect detail with the card. Do not seed from the compacted list index,
  // which changes as other slots fade out. Keep transparent gaps open.
  float2 p = uv * float2(14, 7) + float(layer) * 31.7;
  float fine = 0.55 * cloudNoise(p) + 0.30 * cloudNoise(p * 2.12) + 0.15 * cloudNoise(p * 4.41) - 0.5;
  alpha = saturate(alpha + 1.35 * alpha * (1.0 - alpha) * fine);
  float3 rgb = pow(color.rgb, 2.2) * (1.0 + 0.55 * fine);
  accum = lerp(accum, float4(rgb, 1), alpha);
}

[shader("compute")]
[numthreads(8,8,1)]
void main(uint2 pixel : SV_DispatchThreadID, uint lane : SV_GroupIndex)
{
  uint count = packet.Load(0);
  uint words = (count + 31) / 32;
  if (lane < words) candidates[lane] = 0;
  GroupMemoryBarrierWithGroupSync();
  float3 center = direction(float2((pixel / 8) * 8) + 4.0);
  for (uint i = lane; i < count; i += 64)
  {
    if (overlapsTile(6152 + 68 * i, center))
      InterlockedOr(candidates[i / 32], 1u << (i % 32));
  }
  GroupMemoryBarrierWithGroupSync();
  float3 ray = direction(float2(pixel) + 0.5);
  float4 bank = 0;
  for (uint j = 0; j < words; ++j)
  {
    uint bits = candidates[j];
    while (bits != 0)
    {
      blendCard(32 * j + firstbitlow(bits), ray, bank);
      bits &= bits - 1;
    }
  }
  result[pixel] = bank;
}
