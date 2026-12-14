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

  class Gt7Settings {
  public:
    // Builds the shader-side argument block for SDR output.
    static Gt7Args buildArgs();

    static void showImguiSettings();

    RTX_OPTION_ARGS("rtx.tonemap", float, gt7PaperWhiteNits, 250.0f,
                    "Sets the reference brightness of white in cd/m^2 for the GT7 curve and highlight color rolloff. The reference value is 250.",
                    args.minValue = 100.0f,
                    args.maxValue = 1000.0f);

    RTX_OPTION_ARGS("rtx.tonemap", float, gt7SaturationBoost, 1.0f,
                    "Boosts color saturation in shadows and midtones. The boost fades in bright highlights. 1.0 disables the boost.",
                    args.minValue = 1.0f,
                    args.maxValue = 2.0f);
  };

}
