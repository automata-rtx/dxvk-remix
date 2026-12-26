#include "../../../src/dxvk/rtx_render/rtx_dusklight_palette.h"

#include <limits>
#include <stdexcept>

namespace {
  struct Vertex {
    float position[3];
    float weights[3];
    uint8_t joints[4];
  };

  struct Stream {
    const Vertex* ptr;
    size_t bytes;
    size_t offset;
    bool defined() const { return ptr != nullptr; }
    size_t offsetFromSlice() const { return offset; }
    size_t stride() const { return sizeof(Vertex); }
    size_t length() const { return bytes; }
    const void* mapPtr(size_t start) const { return reinterpret_cast<const uint8_t*>(ptr) + start; }
  };

  struct Mesh {
    Stream blendIndicesBuffer;
    Stream blendWeightBuffer;
    uint32_t vertexCount;
    uint32_t numBonesPerVertex;
    int rigidBone = -1;
  };
}

int main() {
  using namespace dxvk::dusklight;
  static_assert(isGroupSlot(0x4455534b4c4b0101ull));
  static_assert(isGroupSlot(0x4a33abcdef011234ull));
  static_assert(!isGroupSlot(0x4455534b52440100ull));
  static_assert(!isGroupSlot(0));

  Vertex data[] = {
    { {}, { 0.5f, 0.25f, 0.25f }, { 3, 5, 6, 255 } },
    { {}, { 0.5f, 0.f, 0.f }, { 8, 0, 0, 49 } }
  };
  Mesh mesh { { data, sizeof(data), offsetof(Vertex, joints) },
              { data, sizeof(data), offsetof(Vertex, weights) }, 2, 4 };
  auto check = [&](uint32_t count, const char* message) {
    if (requiredGroupJoints(mesh) != count) {
      throw std::runtime_error(message);
    }
  };

  check(50, "The inferred fourth weight addresses joint 49");
  data[1].weights[0] = 1.f;
  check(9, "Zero-weight padding must not increase the palette");
  data[1].weights[0] = 1.5f;
  check(0, "Excessive weights");
  data[1].weights[0] = std::numeric_limits<float>::quiet_NaN();
  check(0, "Nonfinite weights");
  data[1].weights[0] = 0.5f;
  data[1].joints[3] = 255;
  check(256, "Full byte-indexed palette");
  mesh.blendIndicesBuffer.bytes -= 1;
  check(0, "Truncated index stream");
  mesh.blendIndicesBuffer.bytes += 1;
  mesh.numBonesPerVertex = 5;
  check(0, "Unsupported influence count");
  mesh.numBonesPerVertex = 1;
  check(9, "One influence always carries the full weight");
  mesh.blendWeightBuffer.ptr = nullptr;
  check(0, "Unmapped weights");
  mesh.rigidBone = 14;
  check(15, "A rigid replacement needs no vertex weight stream");
}
