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
#include <iostream>

#include "../../test_utils.h"
#include "../../../src/dxvk/rtx_render/rtx_remix_mesh.h"

namespace dxvk {
  Logger Logger::s_instance("test_remix_mesh.log");
}

namespace {
  using namespace dxvk;

  void check(bool condition, const char* message) {
    if (!condition) {
      throw DxvkError(message);
    }
  }

  GeometryHashes hashSurface(const remixapi_MeshInfoSurfaceTriangles& surface) {
    GeometryHashes hashes;
    hashRemixSurface(surface, hashes);
    return hashes;
  }

  bool sameGeometry(const GeometryHashes& a, const GeometryHashes& b) {
    return a.getHashForRule<rules::FullGeometryHash>() == b.getHashForRule<rules::FullGeometryHash>();
  }

  bool sameBucket(const GeometryHashes& a, const GeometryHashes& b) {
    return a.getHashForRule<rules::TopologicalHash>() == b.getHashForRule<rules::TopologicalHash>();
  }

  void testVertexFields() {
    remixapi_HardcodedVertex vertices[3] {};
    vertices[1].position[0] = 1.f;
    vertices[2].position[1] = 1.f;
    uint32_t indices[] = { 0, 1, 2 };
    remixapi_MeshInfoSurfaceTriangles surface {};
    surface.vertices_values = vertices;
    surface.vertices_count = 3;
    surface.indices_values = indices;
    surface.indices_count = 3;
    const auto original = hashSurface(surface);

    vertices[2].position[1] = 2.f;
    const auto moved = hashSurface(surface);
    check(!sameGeometry(original, moved) && sameBucket(original, moved), "positions should only change the vertex data");
    check(original[HashComponents::VertexTexcoord] == moved[HashComponents::VertexTexcoord], "positions changed the UV hash");
    vertices[2].position[1] = 1.f;

    remixapi_HardcodedVertex copy[] = { vertices[0], vertices[1], vertices[2] };
    surface.vertices_values = copy;
    surface.material = reinterpret_cast<remixapi_MaterialHandle>(1);
    surface.skinning_value.bonesPerVertex = 1;
    copy[0]._pad0 = 1;
    copy[1]._pad4 = 2;
    copy[2].texcoordBounds[3] = 0x3c00;
    check(sameGeometry(original, hashSurface(surface)), "relocation, padding, inactive fields or material changed geometry");

    copy[1].texcoord[0] = 1.f;
    const auto mapped = hashSurface(surface);
    check(original[HashComponents::VertexPosition] == mapped[HashComponents::VertexPosition], "UVs changed the position hash");
    check(original[HashComponents::VertexTexcoord] != mapped[HashComponents::VertexTexcoord], "UVs failed to change the UV hash");
    check(!sameBucket(original, mapped), "changed UVs could reuse the previous buffer");
    copy[1].texcoord[0] = 0.f;

    surface.flags = REMIXAPI_MESH_INFO_SURFACE_TRIANGLES_BIT_TEXCOORD_BOUNDS;
    const auto bounded = hashSurface(surface);
    check(original[HashComponents::VertexLayout] != bounded[HashComponents::VertexLayout], "bounds flag missing from layout");
    copy[2].texcoordBounds[3] = 0;
    check(!sameBucket(bounded, hashSurface(surface)), "active bounds missing from identity");
    surface.flags = 0;

    copy[2].normal[2] = 1.f;
    check(!sameBucket(original, hashSurface(surface)), "normals missing from identity");
    copy[2].normal[2] = 0.f;
    copy[1].color = 1;
    check(!sameBucket(original, hashSurface(surface)), "colors missing from identity");
    copy[1].color = 0;

    std::swap(indices[1], indices[2]);
    const auto reversed = hashSurface(surface);
    check(original[HashComponents::Indices] != reversed[HashComponents::Indices], "index order missing from identity");
    check(original[HashComponents::VertexPosition] == reversed[HashComponents::VertexPosition], "indices changed the position hash");
    surface.indices_count = 0;
    surface.indices_values = nullptr;
    const auto unindexed = hashSurface(surface);
    check(!sameGeometry(original, unindexed) && sameGeometry(unindexed, hashSurface(surface)), "incorrect nonindexed identity");
  }

  void testSkinning() {
    remixapi_HardcodedVertex vertices[3] {};
    float weights[] = { 1.f, 1.f, 1.f, 0.f };
    uint32_t bones[] = { 0, 1, 2, 0 };
    remixapi_MeshInfoSurfaceTriangles surface {};
    surface.vertices_values = vertices;
    surface.vertices_count = 3;
    const auto rigid = hashSurface(surface);
    surface.skinning_hasvalue = true;
    surface.skinning_value = { 1, weights, 4, bones, 4 };
    const auto skinned = hashSurface(surface);
    check(rigid[HashComponents::VertexLayout] != skinned[HashComponents::VertexLayout], "skinning missing from layout");
    weights[3] = 1.f;
    bones[3] = 3;
    check(sameGeometry(skinned, hashSurface(surface)), "unused skinning entries affected identity");
    weights[2] = 0.5f;
    check(!sameBucket(skinned, hashSurface(surface)), "blend weights missing from identity");
    weights[2] = 1.f;
    bones[2] = 3;
    check(!sameBucket(skinned, hashSurface(surface)), "bone indices missing from identity");
  }
}

int main() {
  try {
    testVertexFields();
    testSkinning();
  } catch (const dxvk::DxvkError& error) {
    std::cerr << error.message() << std::endl;
    return 1;
  }
  return 0;
}
