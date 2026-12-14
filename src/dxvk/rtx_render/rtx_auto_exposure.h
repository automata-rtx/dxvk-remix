/*
* Copyright (c) 2023, NVIDIA CORPORATION. All rights reserved.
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

#include <atomic>
#include <mutex>

#include "dxvk_format.h"
#include "dxvk_include.h"
#include "dxvk_context.h"
#include "rtx_resources.h"

#include "../spirv/spirv_code_buffer.h"
#include "../util/util_matrix.h"
#include "rtx_options.h"
#include "rtx/pass/tonemap/tonemapping.h"

namespace dxvk {

  class DxvkDevice;

  class DxvkAutoExposure: public CommonDeviceObject {
  public:
    explicit DxvkAutoExposure(DxvkDevice* device);
    ~DxvkAutoExposure();

    void dispatch(
      Rc<DxvkContext> ctx,
      const Resources::RaytracingOutput& rtOutput,
      const float frameTimeMilliseconds,
      bool resetHistory);

    void showImguiSettings();

    void createResources(Rc<DxvkContext> ctx);
    const Resources::Resource& getExposureTexture() const { return m_exposure; }

  private:

    bool prepareReadout();
    void showReadout();

    Resources::Resource m_exposure;
    Resources::Resource m_exposureHistogram;
    Rc<DxvkBuffer> m_readout;
    std::atomic<bool> m_requestReadout = false;
    std::mutex m_readoutMutex;
    AutoExposureDebugStats m_stats = {};

    bool m_resetState = true;
    ExposureAverageMode m_previousMode = ExposureAverageMode::Median;

    RTX_OPTION("rtx.autoExposure", bool, enabled, true, "Automatically adjusts exposure so that the image won't be too bright or too dark.");

    RTX_OPTION("rtx.autoExposure", ExposureAverageMode, exposureAverageMode, ExposureAverageMode::Median,
               "0: Mean, 1: Median, 2: Trimmed. Trimmed averages log luminance between two percentiles to reduce the influence of dark shadows and bright highlights.");
    RTX_OPTION("rtx.autoExposure", float, autoExposureSpeed, 5.f, "How quickly Mean and Median adapt to light changes, in half-lives per second.");
    RTX_OPTION("rtx.autoExposure", float, evMinValue, -2.0f, "Lower bound of the Mean and Median histogram in EV100.");
    RTX_OPTION("rtx.autoExposure", float, evMaxValue, 5.f, "Upper bound of the Mean and Median histogram in EV100.");
    RTX_OPTION("rtx.autoExposure", bool, exposureCenterMeteringEnabled, false, "Gives higher weight to pixels around the screen center.");
    RTX_OPTION_ARGS("rtx.autoExposure", float, centerMeteringSize, 0.5f, "Radius of the center metering area as a fraction of screen width.",
                    args.minValue = 0.01f, args.maxValue = 1.0f);

    // Trimmed metering
    RTX_OPTION_ARGS("rtx.autoExposure", float, keyValue, 0.18f, "Target mid-gray luminance for trimmed metering.",
                    args.minValue = 0.02f, args.maxValue = 0.60f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, adaptationStrength, 0.85f, "How much of the trimmed exposure adjustment to apply. Zero keeps exposure at 1. Lower values preserve brightness differences between scenes.",
                    args.minValue = 0.0f, args.maxValue = 1.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, histogramLowPercentile, 0.25f, "Fraction of the darkest metering weight to exclude from the trimmed average.",
                    args.minValue = 0.0f, args.maxValue = 0.9f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, histogramHighPercentile, 0.95f, "Upper percentile of the trimmed average. At 0.95 the brightest 5% of metering weight is excluded.",
                    args.minValue = 0.5f, args.maxValue = 1.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, softLimitCenterEV, 1.5f, "Center of the trimmed metering range in EV100. Extreme scene brightness is compressed towards this value.",
                    args.minValue = -8.0f, args.maxValue = 16.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, softLimitRangeEV, 6.0f, "Maximum distance in stops from the soft limit center before applying adaptation strength.",
                    args.minValue = 0.5f, args.maxValue = 16.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, tauBrighten, 1.0f, "Time constant in seconds for brightening the image when entering a dark area in Trimmed mode.",
                    args.minValue = 0.05f, args.maxValue = 4.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, tauDarken, 0.18f, "Time constant in seconds for darkening the image when entering a bright area in Trimmed mode.",
                    args.minValue = 0.02f, args.maxValue = 2.0f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, deadbandEV, 0.10f, "Hold trimmed exposure for changes smaller than this many stops to suppress flicker.",
                    args.minValue = 0.0f, args.maxValue = 0.5f);
    RTX_OPTION_ARGS("rtx.autoExposure", float, cutSnapThresholdEV, 4.0f, "Snap to the trimmed exposure target when it differs from the current value by more than this many stops. Zero disables this threshold.",
                    args.minValue = 0.0f, args.maxValue = 20.0f);

    RTX_OPTION("rtx.autoExposure", bool, useExposureCompensation, false, "Uses a curve to determine the importance of different exposure levels when calculating average exposure.");
    RTX_OPTION("rtx.autoExposure", float, exposureWeightCurve0, 1.f, "Curve control point 0.");
    RTX_OPTION("rtx.autoExposure", float, exposureWeightCurve1, 1.f, "Curve control point 1.");
    RTX_OPTION("rtx.autoExposure", float, exposureWeightCurve2, 1.f, "Curve control point 2.");
    RTX_OPTION("rtx.autoExposure", float, exposureWeightCurve3, 1.f, "Curve control point 3.");
    RTX_OPTION("rtx.autoExposure", float, exposureWeightCurve4, 1.f, "Curve control point 4.");
  };
  
}
