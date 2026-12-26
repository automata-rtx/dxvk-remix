#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dxvk::dusklight {
  constexpr bool isGroupSlot(uint64_t key) {
    return (key >> 8) == 0x4455534b4c4b01ull || (key >> 48) == 0x4a33;
  }

  // The shader reconstructs the last weight and indexes the supplied palette directly.
  // Scan each new host mesh once before it can suppress the game's original sections.
  template<typename Geometry>
  uint32_t requiredGroupJoints(const Geometry& g) {
    if (g.rigidBone >= 0) {
      return uint32_t(g.rigidBone) + 1;
    }
    const auto& indices = g.blendIndicesBuffer;
    const auto& weights = g.blendWeightBuffer;
    const auto n = g.numBonesPerVertex;
    if (!n || n > 4 || !g.vertexCount || !indices.defined() || !weights.defined()) {
      return 0;
    }
    auto readable = [&](const auto& buffer, size_t bytes) {
      return buffer.stride() >= bytes && buffer.length() >=
        buffer.offsetFromSlice() + size_t(g.vertexCount - 1) * buffer.stride() + bytes;
    };
    if (!readable(indices, 4) || !readable(weights, (n - 1) * sizeof(float))) {
      return 0;
    }
    const auto* ids = static_cast<const uint8_t*>(indices.mapPtr(indices.offsetFromSlice()));
    const auto* values = static_cast<const uint8_t*>(weights.mapPtr(weights.offsetFromSlice()));
    if (!ids || !values) {
      return 0;
    }
    uint32_t count = 0;
    for (size_t i = 0; i < g.vertexCount; ++i) {
      float remaining = 1.f;
      for (size_t j = 0; j < n; ++j) {
        float w = remaining;
        if (j + 1 < n) {
          std::memcpy(&w, values + weights.stride() * i + j * sizeof(float), sizeof(w));
        }
        remaining -= w;
        if (!std::isfinite(w) || w < -0.0001f || remaining < -0.0001f) {
          return 0;
        }
        if (w > 0.f) {
          count = std::max(count, uint32_t(ids[i * indices.stride() + j]) + 1);
        }
      }
    }
    return count;
  }
}
