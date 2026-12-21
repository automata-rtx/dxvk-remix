#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

namespace dxvk {

  // ABI shared with Aurora's DusklightFogV1 export lookup and the G-buffer's ByteAddressBuffer.
  // The original projection is folded into the denominator to retain precision at long range.
  struct DusklightFogV1Data {
    uint32_t type; // GX perspective mode, zero disables
    uint32_t rgb;  // 0x00RRGGBB
    float a, bMinusP, negQ, c;
    float xScale, xBias; // normalized horizontal coordinate -> distance from range centre
    float k[10];

    bool valid() const {
      if (type == 0)
        return true;
      if ((type != 2 && (type < 4 || type > 7)) || rgb > 0xffffffu ||
          !std::isfinite(a) || !std::isfinite(bMinusP) || !std::isfinite(negQ) ||
          !std::isfinite(c) || !std::isfinite(xScale) || !std::isfinite(xBias))
        return false;
      for (float sample : k) {
        if (!std::isfinite(sample) || sample < 0.f)
          return false;
      }
      return true;
    }
  };
  static_assert(sizeof(DusklightFogV1Data) == 72 && offsetof(DusklightFogV1Data, k) == 32);

  // Private SDK wire format. Runs start at zero and cover the original transform
  // array exactly. A disabled run stays clear, even between two live rooms.
  struct DusklightSdkFogRangeV1 {
    uint32_t endExclusive;
    DusklightFogV1Data fog;
  };
  static_assert(sizeof(DusklightSdkFogRangeV1) == 76 && offsetof(DusklightSdkFogRangeV1, fog) == 4);

  using DusklightFogRanges = std::vector<DusklightSdkFogRangeV1>;
  using DusklightFogRangesPtr = std::shared_ptr<const DusklightFogRanges>;

  inline bool validDusklightFogRanges(const DusklightSdkFogRangeV1* ranges, uint32_t count, uint32_t transforms) {
    if (!ranges || !count || count > transforms) {
      return false;
    }
    uint32_t start = 0;
    for (uint32_t i = 0; i < count; ++i) {
      const auto& range = ranges[i];
      if (range.endExclusive <= start || range.endExclusive > transforms || !range.fog.valid()) {
        return false;
      }
      start = range.endExclusive;
    }
    return start == transforms;
  }

  // The frame's surface order includes BLAS splits and point-instancer copies. Zero
  // means no fog. Every other entry is a byte offset into this same buffer.
  class DusklightFogTable {
    struct Less {
      bool operator()(const DusklightFogV1Data& lhs, const DusklightFogV1Data& rhs) const {
        return std::memcmp(&lhs, &rhs, sizeof(lhs)) < 0;
      }
    };

    std::map<DusklightFogV1Data, uint32_t, Less> m_offsets;
    std::vector<uint32_t> m_words;
    uint32_t m_surfaceCount = 0;

  public:
    void reset(uint32_t surfaceCount) {
      m_offsets.clear();
      m_words.clear();
      m_surfaceCount = surfaceCount;
    }

    void set(uint32_t index, const DusklightFogV1Data& fog) {
      if (!fog.type || index >= m_surfaceCount)
        return;
      if (m_words.empty())
        m_words.resize(m_surfaceCount, 0u);
      const auto [it, added] = m_offsets.try_emplace(fog, uint32_t(m_words.size() * sizeof(uint32_t)));
      if (added) {
        const size_t pos = m_words.size();
        m_words.resize(pos + sizeof(fog) / sizeof(uint32_t));
        std::memcpy(m_words.data() + pos, &fog, sizeof(fog));
      }
      m_words[index] = it->second;
    }

    // Point instancers reserve contiguous surface slots before GPU visibility
    // testing. Intern once per validated run, regardless of its clump count.
    void setRanges(uint32_t base, size_t transforms, const DusklightFogRanges& ranges) {
      if (ranges.empty() || ranges.back().endExclusive != transforms ||
          base >= m_surfaceCount || transforms > m_surfaceCount - base) {
        return;
      }
      uint32_t start = base;
      for (const auto& range : ranges) {
        const uint32_t end = base + range.endExclusive;
        if (range.fog.type) {
          set(start, range.fog);
          std::fill(m_words.begin() + start + 1, m_words.begin() + end, m_words[start]);
        }
        start = end;
      }
    }

    const std::vector<uint32_t>& words() const { return m_words; }
  };
}
