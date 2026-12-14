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
#pragma once

#include <cstring>
#include <string>

#include <remix/remix_c.h>

#include "rtx_hashing.h"

namespace dxvk {
  // The caller validates the vertex, index and skinning spans before hashing.
  inline void hashRemixSurface(const remixapi_MeshInfoSurfaceTriangles& surface, GeometryHashes& hashes) {
    const uint32_t bounds = surface.flags & REMIXAPI_MESH_INFO_SURFACE_TRIANGLES_BIT_TEXCOORD_BOUNDS;
    const uint32_t bonesPerVertex = surface.skinning_hasvalue ? surface.skinning_value.bonesPerVertex : 0;
    const uint32_t layout[] = { bounds, bonesPerVertex };
    hashes[HashComponents::VertexLayout] = XXH3_64bits(layout, sizeof(layout));

    XXH64_hash_t positions = kEmptyHash;
    XXH64_hash_t texcoords = kEmptyHash;
    XXH64_hash_t attributes = kEmptyHash;
    for (size_t i = 0; i < surface.vertices_count; ++i) {
      const auto& vertex = surface.vertices_values[i];
      positions = XXH3_64bits_withSeed(vertex.position, sizeof(vertex.position), positions);
      texcoords = XXH3_64bits_withSeed(vertex.texcoord, sizeof(vertex.texcoord), texcoords);
      if (bounds) {
        texcoords = XXH3_64bits_withSeed(vertex.texcoordBounds, sizeof(vertex.texcoordBounds), texcoords);
      }
      attributes = XXH3_64bits_withSeed(vertex.normal, sizeof(vertex.normal), attributes);
      attributes = XXH3_64bits_withSeed(&vertex.color, sizeof(vertex.color), attributes);
    }
    if (bonesPerVertex) {
      const auto& skinning = surface.skinning_value;
      const size_t count = surface.vertices_count * bonesPerVertex;
      attributes = XXH3_64bits_withSeed(skinning.blendWeights_values, count * sizeof(float), attributes);
      attributes = XXH3_64bits_withSeed(skinning.blendIndices_values, count * sizeof(uint32_t), attributes);
    }

    hashes[HashComponents::VertexPosition] = positions;
    hashes[HashComponents::VertexTexcoord] = texcoords;
    hashes[HashComponents::Indices] = surface.indices_count
      ? XXH3_64bits(surface.indices_values, surface.indices_count * sizeof(uint32_t))
      : kEmptyHash;

    // A cache hit with unchanged positions can reuse the entire vertex buffer.
    // Keep immutable API surfaces with different attributes in separate topology buckets.
    const uint64_t descriptor[] = {
      surface.vertices_count, surface.indices_count, hashes[HashComponents::VertexLayout], texcoords, attributes
    };
    hashes[HashComponents::GeometryDescriptor] = XXH3_64bits(descriptor, sizeof(descriptor));
    hashes.precombine();
  }
}
