#pragma once

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <ostream>
#include <string_view>

namespace dxvk::drawDiagnostics {
  struct FrameRange {
    uint32_t start = 0;
    uint32_t count = 1;

    bool contains(uint64_t frame) const {
      return frame >= start && frame - start < count;
    }

    static std::optional<FrameRange> parse(std::string_view first, std::string_view length) {
      auto parseValue = [](std::string_view text, uint32_t& value) {
        if (text.empty()) {
          return true;
        }
        const auto* pEnd = text.data() + text.size();
        const auto result = std::from_chars(text.data(), pEnd, value);
        return result.ec == std::errc() && result.ptr == pEnd;
      };

      FrameRange range;
      if (!parseValue(first, range.start) || !parseValue(length, range.count)) {
        return std::nullopt;
      }
      return range;
    }
  };

  struct DrawCounter {
    uint32_t device;
    uint64_t frame = 0;
    uint64_t draw = 0;

    void endFrame() {
      ++frame;
      draw = 0;
    }
  };

  inline void writeHash(std::ostream& output, uint64_t hash) {
    output << "\"0x" << std::hex << std::setfill('0') << std::setw(16) << hash << std::dec << '"';
  }

  // API names and reasons are controlled literals. Never interpolate game strings into JSON.
  struct DrawDecision {
    std::optional<uint32_t> rtxDraw;
    const char* pReason = "unclassified";
    const char* pDisposition = nullptr;

    void write(std::ostream& output, const DrawCounter& id, const char* pApi, uint32_t flags,
               bool converted, bool originalDraw) const {
      const char* pOutcome = pDisposition ? pDisposition
        : converted ? "converted" : originalDraw ? "rasterized" : "ignored";
      output << "{\"device\":" << id.device << ",\"frame\":" << id.frame << ",\"draw\":" << id.draw
             << ",\"api\":\"" << pApi << "\",\"rtxDraw\":";
      if (rtxDraw) {
        output << *rtxDraw;
      } else {
        output << "null";
      }
      output << ",\"disposition\":\"" << pOutcome << "\",\"reason\":\"" << pReason
             << "\",\"prepareFlags\":" << flags << ",\"originalDraw\":" << std::boolalpha << originalDraw;
    }
  };
}
