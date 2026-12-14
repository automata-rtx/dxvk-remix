/*
* Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a
* copy of this software and associated documentation files (the "Software"),
* to deal in the Software without restriction, including without limitation
* the rights to use, copy, modify, merge, publish, distribute, sublicense,
* and/or sell copies of the Software, and to permit persons to whom the
* Software is furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
* THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
* DEALINGS IN THE SOFTWARE.
*/
#include "rtx/concept/surface/texture_projection.slangh"

RWStructuredBuffer<float4> results;

[shader("compute")]
[numthreads(1, 1, 1)]
void testTextureProjection()
{
  float2 uv[3] = { float2(0, 0), float2(2, 0), float2(0, 4) };
  const float3 bary = float3(0.5f, 0.25f, 0.25f);
  const float2 hit = projectTextureCoordinates(uv, float3(1, 2, 4), bary);
  results[0] = float4(hit, uv[1] - uv[0]);
  const float2 dv = uv[2] - uv[0];
  const float2 singular = projectTextureCoordinates(uv, float3(-1, 1, 1), bary);
  results[1] = float4(dv, singular);
  for (uint i = 0; i < 4; ++i)
  {
    results[i + 2] = unpackTextureDivisor(float3(2, 3, 4), i + 1);
  }
}
