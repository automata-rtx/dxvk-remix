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

#include "rtx_agx.h"
#include "rtx_imgui.h"

namespace dxvk {

  AgxArgs AgxSettings::buildArgs() {
    AgxArgs args = {};
    constexpr float kMiddleGrayLog2 = -2.473931f;
    float pivot = kMiddleGrayLog2;
    float contrast = std::max(agxContrast(), 0.01f);

    switch (agxLook()) {
    case AgxLook::Golden:
      args.lookSlope = Vector3(1.0f, 0.9f, 0.5f);
      args.lookPower = 0.8f;
      args.lookSaturation = 0.8f;
      break;
    case AgxLook::Punchy:
      args.lookSlope = Vector3(1.0f, 1.0f, 1.0f);
      args.lookPower = 1.35f;
      args.lookSaturation = 1.4f;
      break;
    case AgxLook::GT7Match:
      // Fit to local GT7 at 250 nits. Shift the AgX log window up three
      // stops and restore midtones in the look. The wider window keeps
      // shadow detail that Punchy loses when increasing saturation.
      pivot += 3.0f;
      contrast *= 0.885f;
      args.lookSlope = Vector3(1.526f, 1.526f, 1.526f);
      args.lookPower = 0.855f;
      args.lookSaturation = 1.30f;
      break;
    case AgxLook::None:
    default:
      args.lookSlope = Vector3(1.0f, 1.0f, 1.0f);
      args.lookPower = 1.0f;
      args.lookSaturation = 1.0f;
      break;
    }

    args.lookSaturation *= std::max(agxSaturation(), 0.0f);

    // Local exposure fusion and final combine share the encoding range.
    args.minEv = pivot - 10.0f / contrast;
    args.maxEv = pivot + 6.5f / contrast;

    return args;
  }

  void AgxSettings::showImguiSettings() {
    ImGui::Indent();
    RemixGui::Combo("AgX Look", &agxLookObject(), "None\0Golden\0Punchy\0GT7 Match\0");
    RemixGui::DragFloat("AgX Saturation", &agxSaturationObject(), 0.01f, 0.f, 2.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    RemixGui::DragFloat("AgX Contrast", &agxContrastObject(), 0.01f, 0.25f, 4.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);

    const AgxArgs args = buildArgs();
    ImGui::Text("Range %.2f to %.2f log2 (%.1f stops)", args.minEv, args.maxEv, args.maxEv - args.minEv);
    ImGui::Unindent();
  }

}
