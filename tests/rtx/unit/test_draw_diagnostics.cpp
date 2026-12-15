#include <iostream>
#include <sstream>
#include <stdexcept>

#include "../../../src/d3d9/d3d9_draw_record.h"

namespace {
  using namespace dxvk::drawDiagnostics;

  void require(bool condition, const char* pMessage) {
    if (!condition) {
      throw std::runtime_error(pMessage);
    }
  }

  void testRange() {
    auto defaults = FrameRange::parse("", "");
    require(defaults && defaults->contains(0) && !defaults->contains(1), "Default capture must cover one frame.");
    auto range = FrameRange::parse("50", "2");
    require(range && !range->contains(49) && range->contains(50) && range->contains(51) && !range->contains(52),
            "Capture must cover exactly the requested frames.");
    require(!FrameRange::parse("", "0")->contains(0), "Zero count must disable capture.");
    require(FrameRange::parse("4294967295", "2")->contains(4294967296ull), "The end frame must not wrap.");
    for (const auto* pValue : { "-1", " 1", "+1", "0x10", "1x", "4294967296" }) {
      require(!FrameRange::parse(pValue, "") && !FrameRange::parse("", pValue), "Invalid frame setting accepted.");
    }
  }

  void testRecords() {
    DrawCounter id { 3 };
    DrawDecision decision;
    decision.pReason = "geometry";
    decision.rtxDraw = 0;
    std::ostringstream converted;
    decision.write(converted, id, "DrawIndexedPrimitive", 7, true, true);
    require(converted.str() == R"({"device":3,"frame":0,"draw":0,"api":"DrawIndexedPrimitive","rtxDraw":0,"disposition":"converted","reason":"geometry","prepareFlags":7,"originalDraw":true)",
            "A vertex capture draw must retain both preparation decisions.");

    ++id.draw;
    decision = {};
    decision.pDisposition = "post_injection";
    decision.pReason = "already_injected";
    std::ostringstream post;
    decision.write(post, id, "DrawPrimitiveUP", 0, false, false);
    require(post.str() == R"({"device":3,"frame":0,"draw":1,"api":"DrawPrimitiveUP","rtxDraw":null,"disposition":"post_injection","reason":"already_injected","prepareFlags":0,"originalDraw":false)",
            "Post-injection records must advance without carrying over an RTX index.");

    id.endFrame();
    require(id.device == 3 && id.frame == 1 && id.draw == 0, "EndFrame must restart the draw sequence.");
    decision = {};
    std::ostringstream ordinary;
    decision.write(ordinary, id, "DrawIndexedPrimitiveUP", 6, false, true);
    require(ordinary.str().find(R"("disposition":"rasterized")") != std::string::npos, "Missing raster fallback.");
    std::ostringstream ignored;
    decision.write(ignored, id, "DrawPrimitive", 0, false, false);
    require(ignored.str().find(R"("disposition":"ignored")") != std::string::npos, "Missing ignored draw.");

    std::ostringstream hashes;
    writeHash(hashes, 1);
    writeHash(hashes, UINT64_MAX);
    hashes << 15;
    require(hashes.str() == R"("0x0000000000000001""0xffffffffffffffff"15)", "Hash precision or decimal formatting lost.");
  }
}

int main() {
  try {
    testRange();
    testRecords();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
