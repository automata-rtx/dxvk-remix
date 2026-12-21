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

  DusklightFogRanges ranges {{2, a}, {4, {}}, {7, b}, {8, a}};
  require(validDusklightFogRanges(ranges.data(), 4, 8), "Mixed room ranges rejected");
  require(!validDusklightFogRanges(nullptr, 1, 1), "Null ranges accepted");
  require(!validDusklightFogRanges(ranges.data(), 0, 8), "Empty ranges accepted");
  require(!validDusklightFogRanges(ranges.data(), 4, 7), "Range past final transform accepted");
  require(!validDusklightFogRanges(ranges.data(), 4, 9), "Uncovered final transform accepted");
  auto bad = ranges;
  bad[1].endExclusive = 2;
  require(!validDusklightFogRanges(bad.data(), 4, 8), "Duplicate endpoint accepted");
  bad[1].endExclusive = 1;
  require(!validDusklightFogRanges(bad.data(), 4, 8), "Reversed range accepted");
  bad[1] = {4, invalid};
  require(!validDusklightFogRanges(bad.data(), 4, 8), "Unsupported SDK fog mode accepted");
  const DusklightSdkFogRangeV1 single {1, {}};
  require(validDusklightFogRanges(&single, 1, 1), "Ordinary disabled instance rejected");

  // Adjacent instanced surfaces, with a non-instanced draw on either side.
  table.reset(10);
  table.setRanges(3, 8, ranges);
  table.setRanges(1, 7, ranges);
  require(words.empty(), "Mismatched transform layout touched unrelated surfaces");
  table.set(0, a);
  table.set(9, b);
  table.setRanges(1, 8, ranges);
  require(words.size() == 10 + 2 * 18, "Instance ranges duplicated existing records");
  require(words[1] == words[0] && words[2] == words[0] && words[8] == words[0], "Room A mapping");
  require(!words[3] && !words[4], "Disabled clumps inherited adjacent fog");
  require(words[5] == words[9] && words[6] == words[9] && words[7] == words[9], "Room B mapping");
  table.reset(8);
  table.setRanges(0, 8, {{8, {}}});
  require(words.empty(), "All disabled SDK draw requested stale table");
}
