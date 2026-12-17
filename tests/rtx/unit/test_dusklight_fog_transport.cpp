#include "../../../src/dxvk/rtx_render/rtx_dusklight_fog.h"

#include <limits>
#include <stdexcept>

static void require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

int main() {
  using namespace dxvk;
  DusklightFogV1Data a { 2, 0xb67858u, 1.f / 63000.f, 0.f, 1.f, -3000.f / 63000.f, 2.f, -1.f,
                         {4.f, 4.f, 4.f, 4.f, 4.f, 4.f, 4.f, 4.f, 4.f, 5.f} };
  require(a.valid(), "Negative start rejected");
  auto b = a;
  b.k[9] += 1.f;
  auto invalid = a;
  invalid.k[5] = std::numeric_limits<float>::infinity();
  require(!invalid.valid(), "Nonfinite range accepted");
  invalid = a;
  invalid.type = 10;
  require(!invalid.valid(), "Orthographic mode accepted");

  DusklightFogTable table;
  table.reset(5);
  table.set(0, {});
  require(table.words().empty(), "Disabled draws requested GPU data");
  table.set(1, a);
  table.set(2, b);
  table.set(4, a);
  const auto& words = table.words();
  require(words.size() == 5 + 2 * 18, "Expected exactly two 72-byte states");
  require(words[0] == 0 && words[3] == 0, "Missing surfaces must be clear");
  require(words[1] == 20 && words[2] == 92 && words[4] == 20, "Surface byte offsets");
  require(words[5] == 2 && words[6] == a.rgb, "Shader mode or RGB mismatch");
  require(std::memcmp(words.data() + words[2] / 4, &b, sizeof(b)) == 0, "Shader layout mismatch");
  table.reset(2);
  require(words.empty(), "Stale table on frame change");
  table.set(1, b);
  require(words.size() == 20 && words[0] == 0 && words[1] == 8, "Stale indices after reorder");
}
