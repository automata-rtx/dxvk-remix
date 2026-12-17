#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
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

    const std::vector<uint32_t>& words() const { return m_words; }
  };
}
