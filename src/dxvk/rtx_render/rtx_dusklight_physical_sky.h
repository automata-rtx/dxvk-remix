#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>

namespace dxvk {
  // Private x64 contract with AuroraPhysicalSkyV1. An all-zero snapshot
  // clears the override. Active snapshots carry normalized game colours.
  struct DusklightPhysicalSkyV1 {
    float sky[4], inner[4], outer[4], top[4], bottom[4], shadow[4];
    // V2 bottom.a carries normalized haze falloff (0..1 maps to 0..200%).
    float sun[4], moon[4]; // unit direction toward the body, visibility
    float weather[4]; // cloud coverage, wind offset X/Z, moon phase
    float controls[4]; // palette match, intensity, cloud strength, Twilight

    bool valid() const {
      const auto unit = [](float x) { return x >= 0.f && x <= 1.f; };
      const auto color = [&](const float* c) { return unit(c[0]) && unit(c[1]) && unit(c[2]) && unit(c[3]); };
      const auto body = [&](const float* v) {
        const float length2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        return unit(v[3]) && std::abs(length2 - 1.f) < 0.01f;
      };
      return sky[3] == 1.f && color(sky) && color(inner) && color(outer) &&
             color(top) && color(bottom) && color(shadow) && body(sun) && body(moon) &&
             unit(weather[0]) && std::abs(weather[1]) <= 65536.f && std::abs(weather[2]) <= 65536.f && unit(weather[3]) &&
             unit(controls[0]) && controls[1] >= 0.f && controls[1] <= 4.f &&
             controls[2] >= 0.f && controls[2] <= 2.f && (controls[3] == 0.f || controls[3] == 1.f);
    }
  };
  static_assert(sizeof(DusklightPhysicalSkyV1) == 160 && offsetof(DusklightPhysicalSkyV1, controls) == 144);

  // V2 submits this packet alongside the unchanged V1 sky. A count of zero
  // clears weather cards and does not require initialized masks. In V2
  // weather.xyz holds the separate horizon model flag and two UV offsets.
  struct DusklightCloudQuad {
    float corners[4][3]; // eye-relative rays in UV order 00, 10, 01, 11
    float color[4]; // normalized sRGB and opacity
    uint32_t texture;
  };
  struct DusklightSkyClouds {
    uint32_t count;
    float heightOffset; // 0.09 * (eyeY - seaLevel), required even when count is zero
    uint8_t masks[3][32][64];
    DusklightCloudQuad quads[600]; // up to 300 placements and their mirrors

    bool valid() const {
      if (count > std::size(quads) || !std::isfinite(heightOffset))
        return false;
      for (uint32_t i = 0; i < count; ++i) {
        const auto& q = quads[i];
        if (q.texture >= std::size(masks))
          return false;
        for (float c : q.color) {
          if (!(c >= 0.f && c <= 1.f))
            return false;
        }
        for (const auto& v : q.corners) {
          const float length2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
          // Mirrored quads retain non-unit lengths for perspective-correct UVs.
          if (!(length2 > 1e-8f && length2 <= 64.f))
            return false;
        }
      }
      return true;
    }
  };
  static_assert(sizeof(DusklightCloudQuad) == 68 && offsetof(DusklightCloudQuad, texture) == 64);
  static_assert(sizeof(DusklightSkyClouds) == 46952 && offsetof(DusklightSkyClouds, quads) == 6152);

  // Only read initialized source data. The CS command retains a shared
  // pointer to this snapshot, never the game's reusable frame storage.
  inline std::shared_ptr<const DusklightSkyClouds> copyDusklightSkyClouds(const DusklightSkyClouds& src) {
    if (!src.valid())
      return nullptr;
    // Avoid initializing the unused tail of the fixed-capacity wire packet.
    struct Snapshot final : DusklightSkyClouds {
      explicit Snapshot(const DusklightSkyClouds& source) {
        count = source.count;
        heightOffset = source.heightOffset;
        if (count != 0) {
          std::memcpy(masks, source.masks, sizeof(masks));
          std::memcpy(quads, source.quads, count * sizeof(quads[0]));
        }
      }
    };
    return std::make_shared<const Snapshot>(src);
  }
}
