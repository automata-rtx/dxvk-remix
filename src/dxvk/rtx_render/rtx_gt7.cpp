/*
* Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a
* copy of this software and associated documentation files (the "Software"),
* to deal in the Software without restriction, including without limitation
* the rights to use, copy, modify, merge, publish, distribute, sublicense,
* and/or sell copies of the Software, and to permit persons to whom the
* Software is furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
* THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
* DEALINGS IN THE SOFTWARE.
*/
#include <algorithm>
#include <cmath>

#include "rtx_gt7.h"
#include "rtx_imgui.h"

namespace dxvk {

  namespace {
    // ST-2084 inverse EOTF, transcribed from the reference.
    float inverseEotfSt2084(float v) {
      const float y = (v * kGt7ReferenceLuminance) / kGt7PqMaxLuminance;
      const float ym = std::pow(std::max(y, 0.0f), kGt7PqM1);
      return std::exp2(kGt7PqM2 * (std::log2(kGt7PqC1 + kGt7PqC2 * ym) - std::log2(1.0f + kGt7PqC3 * ym)));
    }
  }

  Gt7Args Gt7Settings::buildArgs() {
    Gt7Args args = {};

    // GT7 expresses linear framebuffer values in units of 100 cd/m^2.
    const float target = std::max(gt7PaperWhiteNits(), 1.0f) / kGt7ReferenceLuminance;
    args.peakIntensity = target;
    args.inputScale = target;
    args.outputScale = 1.0f / target;

    // Polyphony Digital's initializeCurve() for SDR.
    constexpr float kAlpha = 0.25f;
    const float k = (kGt7CurveLinearSection - 1.0f) / (kAlpha - 1.0f);
    args.kA = target * kGt7CurveLinearSection + target * k;
    args.kB = -target * k * std::exp(kGt7CurveLinearSection / k);
    args.kC = -1.0f / (k * target);

    // All LMS rows sum to one, so a neutral ICtCp intensity needs just one PQ evaluation.
    args.targetUcs = inverseEotfSt2084(target);

    args.saturationBoost = std::max(gt7SaturationBoost(), 1.0f);

    return args;
  }

  void Gt7Settings::showImguiSettings() {
    ImGui::Indent();
    RemixGui::DragFloat("GT7 Paper White (nits)", &gt7PaperWhiteNitsObject(), 1.0f, 100.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);

    RemixGui::DragFloat("GT7 Saturation Boost", &gt7SaturationBoostObject(), 0.01f, 1.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::Unindent();
  }

}
