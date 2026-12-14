/*
* Copyright (c) 2022-2026, NVIDIA CORPORATION. All rights reserved.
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
#ifndef TONEMAPPING_H
#define TONEMAPPING_H

#include "rtx/utility/shader_types.h"

#define AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT              0
#define AUTO_EXPOSURE_EXPOSURE_INPUT_OUTPUT               1
#define AUTO_EXPOSURE_COLOR_INPUT                         2
#define AUTO_EXPOSURE_DEBUG_VIEW_OUTPUT                   3
#define AUTO_EXPOSURE_DEBUG_STATS_OUTPUT                  4

#define TONEMAPPING_HISTOGRAM_COLOR_INPUT                 0
#define TONEMAPPING_HISTOGRAM_HISTOGRAM_INPUT_OUTPUT      1
#define TONEMAPPING_HISTOGRAM_EXPOSURE_INPUT              2

#define TONEMAPPING_TONE_CURVE_HISTOGRAM_INPUT_OUTPUT     0
#define TONEMAPPING_TONE_CURVE_TONE_CURVE_INPUT_OUTPUT    1

#define TONEMAPPING_APPLY_TONEMAPPING_COLOR_INPUT          0
#define TONEMAPPING_APPLY_TONEMAPPING_TONE_CURVE_INPUT     1
#define TONEMAPPING_APPLY_TONEMAPPING_EXPOSURE_INPUT       2
#define TONEMAPPING_APPLY_TONEMAPPING_COLOR_OUTPUT         3

#define TONEMAPPING_TONE_CURVE_SAMPLE_COUNT               256

#define EXPOSURE_HISTOGRAM_SIZE                           256

// Reserve bin zero for black. Fixed-point weights keep a full 8K frame in a uint32.
#define EXPOSURE_HISTOGRAM_MIN_EV100                      (-12.0f)
#define EXPOSURE_HISTOGRAM_MAX_EV100                      (14.0f)
#define EXPOSURE_HISTOGRAM_WEIGHT_SCALE                   64

enum class ExposureAverageMode : uint32_t {
  Mean = 0,
  Median = 1,
  Trimmed = 2,
};

enum class TonemapOperator : uint32_t {
  None = 0,
  ACES = 1,
  AgX = 2,
  GT7 = 3,
};

// Constants

static const uint32_t ditherModeNone = 0;
static const uint32_t ditherModeSpatialOnly = 1;
static const uint32_t ditherModeSpatialTemporal = 2;

// The CPU and shader use the same ST-2084 transfer function and GT7 shoulder.
static const float kGt7PqM1 = 0.1593017578125f;   // (2610 / 4096) / 4
static const float kGt7PqM2 = 78.84375f;          // (2523 / 4096) * 128
static const float kGt7PqC1 = 0.8359375f;         // 3424 / 4096
static const float kGt7PqC2 = 18.8515625f;        // (2413 / 4096) * 32
static const float kGt7PqC3 = 18.6875f;           // (2392 / 4096) * 32
static const float kGt7PqMaxLuminance = 10000.0f; // cd/m^2

// In Gran Turismo 1.0 in the linear frame buffer corresponds to this many cd/m^2.
static const float kGt7ReferenceLuminance = 100.0f;

static const float kGt7CurveLinearSection = 0.444f;

// Constant buffers

struct ToneMappingAutoExposureArgs {
  vec4 weightCurve;

  uint weightScale;
  float deltaTimeSeconds;
  float evMinValue;               // Histogram floor, EV100. See EXPOSURE_HISTOGRAM_MIN_EV100.
  float evRange;                  // Histogram span, EV100.

  uint debugMode;
  uint enableCenterMetering;
  float centerMeteringSize;
  uint resetState;                // Snap instead of easing this frame (first frame, resolution change, camera cut).

  float lowPercentile;            // Fraction of the CDF trimmed off the dark end.
  float highPercentile;           // Upper edge of the CDF window. Always > lowPercentile.
  float keyValue;                 // Target mid grey.
  float adaptationStrength;       // Blends between fixed and metered exposure.

  float tauBrighten;              // Seconds. Applies when the image has to brighten (slow direction).
  float tauDarken;                // Seconds. Applies when the image has to darken (fast direction).
  float softLimitCenterEV;
  float softLimitRangeEV;

  float deadbandEV;               // Hold exposure while the error stays within the deadband.
  float cutSnapThresholdEV;       // Above this single-frame jump, snap. 0 disables.
  uint writeDebugStats;
  uint useExposureCompensation;

  ExposureAverageMode averageMode;
  float autoExposureSpeed;
  float weightCurveEnd;
  uint pad2;
};

// Read back to the CPU for the auto exposure debug readout. Written by thread 0 of the
// reduction pass only when requested, so the copy stays off the hot path when the UI is closed.
struct AutoExposureDebugStats {
  float currentEV;                // Post-adaptation metered scene EV100 currently in force.
  float targetEV;                 // Where adaptation is heading, after strength blend and soft limit.
  float sceneEV;                  // Raw trimmed metering result, before the strength blend.
  float trimmedFraction;          // Share of the histogram that landed inside the percentile window.

  float loPercentileEV;           // EV100 of the first bin inside the window.
  float hiPercentileEV;           // EV100 of the last bin inside the window.
  float exposure;                 // The linear multiplier actually written to the exposure texture.
  uint valid;
};

// AgX look transform and dynamic range, shared by the global and local tone mapping paths.
struct AgxArgs {
  vec3 lookSlope;
  float lookOffset;

  float lookPower;
  float lookSaturation;
  float minEv;                    // Log2 encode floor. Narrowing the range raises contrast.
  float maxEv;
};

// The CPU computes the GT7 shoulder and ST-2084 target once per dispatch.
struct Gt7Args {
  float peakIntensity;
  float kA;
  float kB;
  float kC;

  float targetUcs;
  float inputScale;
  float outputScale;
  float saturationBoost;
};

struct ToneMappingOperatorArgs {
  AgxArgs agx;
  Gt7Args gt7;

  TonemapOperator tonemapOperator;
  uint useLegacyACES;
  uint enableAutoExposure;
  float exposureFactor;
};

struct ToneMappingHistogramArgs {
  float toneCurveMinStops;
  float toneCurveMaxStops;
  uint enableAutoExposure;
  float exposureFactor;
};

struct ToneMappingCurveArgs {
  // Range [0, inf). Without further adjustments, the tone curve will try to fit the entire luminance of the scene into the range
  // [-dynamicRange, 0] in linear photographic stops. Higher values adjust for ambient monitor lighting; perfect conditions -> 17.587 stops.
  float dynamicRange;
  float shadowMinSlope;       // Range [0, inf). Forces the tone curve below a linear value of 0.18 to have at least this slope, making the tone darker.
  float shadowContrast;       // Range [0, inf). Additional gamma power to apply to the tone of the tone curve below shadowContrastEnd
  float shadowContrastEnd;    // Range (-inf, 0]. High endpoint for the shadow contrast effect in linear stops; values above this are unaffected

  float maxExposureIncrease;  // Range [0, inf). Forces the tone curve to not increase luminance values at any point more than this value
  float curveShift;           // Range [0, inf). Amount by which to shift the tone curve up or down. Nonzero values will cause additional clipping!
  uint needsReset;            // Invalidates tone curve history
  float toneCurveMinStops;
  
  float toneCurveMaxStops;
  uint pad0;
  uint pad1;
  uint pad2;
};

struct ToneMappingApplyToneMappingArgs {
  ToneMappingOperatorArgs tone;

  uint toneMappingEnabled;
  uint debugMode;
  uint colorGradingEnabled;
  float contrast;

  vec3 colorBalance;
  float saturation;

  float toneCurveMinStops;
  float toneCurveMaxStops;
  float shadowContrast;
  float shadowContrastEnd;
};

struct FastToneMappingArgs {
  uint enableAutoExposure;
  float exposureFactor;
  uint enableHighlightRecovery;
  uint pad0;

  // Highlight recovery (inverse tonemap): substitute the original HDR back in for pixels that were
  // very bright in HDR and land in the active curve's shoulder. Thresholds are smoothstep edges:
  //   .x/.y = exposed HDR max-channel preserve range
  //   .z/.w = exposed LDR max-channel shoulder range
  vec4 highlightRecoveryThresholds;
};


#endif  // TONEMAPPING_H
