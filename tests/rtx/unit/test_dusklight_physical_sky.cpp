#include <cstring>
#include <limits>
#include <stdexcept>

#include "../../../src/dxvk/rtx_render/rtx_dusklight_physical_sky.h"

int main() {
  dxvk::DusklightPhysicalSkyV1 sky {};
  if (sky.valid()) {
    throw std::runtime_error("Empty snapshot counted as a visible sky");
  }
  sky.sky[3] = 1.f;
  sky.sun[1] = -1.f;
  sky.moon[1] = 1.f;
  sky.weather[1] = -65536.f;
  sky.weather[2] = 65536.f;
  sky.controls[0] = 1.f;
  sky.controls[1] = 4.f;
  sky.controls[2] = 2.f;
  sky.controls[3] = 1.f;
  if (!sky.valid()) {
    throw std::runtime_error("Valid Twilight packet rejected");
  }
  for (size_t i = 0; i < sizeof(sky); i += sizeof(float)) {
    auto invalid = sky;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(reinterpret_cast<unsigned char*>(&invalid) + i, &nan, sizeof(float));
    if (invalid.valid()) {
      throw std::runtime_error("Nonfinite field accepted");
    }
  }
  sky.controls[3] = 0.f;
  sky.sun[1] = 0.f;
  if (sky.valid()) {
    throw std::runtime_error("Zero sun direction accepted");
  }
  sky.sun[2] = 1.f;
  sky.controls[1] = 4.1f;
  if (sky.valid()) {
    throw std::runtime_error("Out-of-range intensity accepted");
  }

  dxvk::DusklightSkyClouds clouds {};
  clouds.heightOffset = -45.f;
  const auto empty = dxvk::copyDusklightSkyClouds(clouds);
  if (!empty || empty->count != 0 || empty->heightOffset != -45.f) {
    throw std::runtime_error("Empty V2 cloud packet did not retain the haze height");
  }
  clouds.heightOffset = std::numeric_limits<float>::quiet_NaN();
  if (clouds.valid()) {
    throw std::runtime_error("Nonfinite haze height accepted");
  }
  clouds.count = 1;
  auto& quad = clouds.quads[0];
  for (auto& v : quad.corners)
    v[1] = -1.25f;
  quad.texture = 2;
  quad.color[3] = 0.75f;
  clouds.heightOffset = -45.f;
  clouds.masks[2][31][63] = 85;
  const auto snapshot = dxvk::copyDusklightSkyClouds(clouds);
  clouds.masks[2][31][63] = 0;
  quad.color[3] = 0.f;
  if (!snapshot || !snapshot->valid() || snapshot->count != 1 || snapshot->heightOffset != -45.f ||
      snapshot->masks[2][31][63] != 85 || snapshot->quads[0].color[3] != 0.75f) {
    throw std::runtime_error("Cloud snapshot lost active data or borrowed game storage");
  }
  for (auto& q : clouds.quads)
    q = quad;
  clouds.count = static_cast<uint32_t>(std::size(clouds.quads));
  if (!dxvk::copyDusklightSkyClouds(clouds)) {
    throw std::runtime_error("Full cloud packet rejected");
  }
  ++clouds.count;
  if (dxvk::copyDusklightSkyClouds(clouds)) {
    throw std::runtime_error("Cloud count exceeded fixed capacity");
  }
  --clouds.count;
  auto& last = clouds.quads[clouds.count - 1];
  last.texture = 3;
  if (clouds.valid()) {
    throw std::runtime_error("Bad cloud texture index accepted");
  }
  last.texture = 0;
  last.color[1] = -0.1f;
  if (clouds.valid()) {
    throw std::runtime_error("Out-of-range cloud color accepted");
  }
  last.color[1] = 1.f;
  last.corners[3][1] = std::numeric_limits<float>::quiet_NaN();
  if (clouds.valid()) {
    throw std::runtime_error("Nonfinite cloud direction accepted");
  }
  last.corners[3][1] = 0.f;
  if (clouds.valid()) {
    throw std::runtime_error("Zero cloud direction accepted");
  }
  last.corners[3][1] = 9.f;
  if (clouds.valid()) {
    throw std::runtime_error("Out-of-range cloud direction accepted");
  }
}
