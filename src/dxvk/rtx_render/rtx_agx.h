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
#pragma once

#include "rtx_option.h"
#include "rtx/pass/tonemap/tonemapping.h"

namespace dxvk {

  enum class AgxLook : uint32_t {
    None = 0,
    Golden = 1,
    Punchy = 2,
    GT7Match = 3,
  };

  class AgxSettings {
  public:
    // Resolves the look preset and the free sliders into the shader-side argument block.
    static AgxArgs buildArgs();

    // Look preset plus free controls. Drawn by whichever tone mapper currently owns the UI.
    static void showImguiSettings();

    RTX_OPTION("rtx.tonemap", AgxLook, agxLook, AgxLook::None,
               "AgX look. 0: None, 1: Golden (warm and muted), 2: Punchy (high contrast and saturation), 3: GT7 Match (calibrated for local tone mapping).");

    RTX_OPTION_ARGS("rtx.tonemap", float, agxSaturation, 1.0f,
                    "Saturation multiplier applied on top of the selected AgX look. 1.0 leaves the look's own saturation alone, 0.0 is monochrome.",
                    args.minValue = 0.0f,
                    args.maxValue = 2.0f);

    RTX_OPTION_ARGS("rtx.tonemap", float, agxContrast, 1.0f,
                    "Controls contrast around the look's gray point. Increase for deeper shadows and brighter highlights. 1.0 preserves the look's range.",
                    args.minValue = 0.25f,
                    args.maxValue = 4.0f);
  };

}
