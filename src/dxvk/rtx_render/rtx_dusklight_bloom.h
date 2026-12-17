#pragma once

#include <cstdint>

namespace dxvk {

  enum class DusklightBloomMode : uint32_t { Invalid, Off, Classic, Dusk };

  // DusklightBloomV1 packs GX bytes in threshold, size, density order, low byte first.
  // Both colours are 0xRRGGBBAA. Mono may be active independently of glow.
  struct DusklightBloomState {
    uint32_t mode = 0;
    uint32_t params = 0;
    uint32_t blendRGBA = 0;
    uint32_t monoRGBA = 0;
    float multiplier = 0;

    constexpr DusklightBloomMode getMode() const { return static_cast<DusklightBloomMode>(mode); }
    constexpr bool soft() const { return (params & (1u << 24)) != 0; }
    constexpr bool glowEnabled() const { return (params & (1u << 25)) != 0; }
    constexpr bool needsComposite() const {
      return (getMode() == DusklightBloomMode::Classic || getMode() == DusklightBloomMode::Dusk)
          && (glowEnabled() || (monoRGBA & 0xffu) != 0);
    }
  };

}
