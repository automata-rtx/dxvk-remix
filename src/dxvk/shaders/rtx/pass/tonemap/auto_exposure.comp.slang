/*
* Copyright (c) 2022-2024, NVIDIA CORPORATION. All rights reserved.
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
#include "rtx/pass/tonemap/tonemapping.slangh"

layout(binding = AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT)
RWTexture1D<uint> InOutHistogram;

layout(binding = AUTO_EXPOSURE_EXPOSURE_INPUT_OUTPUT)
RWTexture1D<float> OutExposure;

layout(binding = AUTO_EXPOSURE_DEBUG_STATS_OUTPUT)
RWStructuredBuffer<AutoExposureDebugStats> OutDebugStats;

layout(binding = AUTO_EXPOSURE_DEBUG_VIEW_OUTPUT)
RWTexture2D<float4> DebugView;

layout(push_constant)
ConstantBuffer<ToneMappingAutoExposureArgs> cb;

groupshared float g_localData[EXPOSURE_HISTOGRAM_SIZE];

// Computes the inclusive prefix sum of val across the entire group.
// For instance, [3, 10, 5, 1, ...] maps to [3, 13, 18, 19, ...]
float computePrefixSum(float val, const uint linearIndex)
{
  GroupMemoryBarrierWithGroupSync();

  // NOTE: WavePrefixSum computes an _ex_clusive prefix sum, so add the original 'val'
  val = WavePrefixSum(val) + val;
  g_localData[linearIndex] = val;
  GroupMemoryBarrierWithGroupSync();

  for (uint k = WaveGetLaneCount(); k < EXPOSURE_HISTOGRAM_SIZE; k *= 2)
  {
    uint blockIndex = linearIndex / k;
    // Propagate prefixSum to the next block for every other block so as to avoid 
    // writing into shared memory cells that are being read in this iteration.
    // This way ith + 1 block will contain prefixSum considering ith block. 
    // Then the next iteration will double the block size.    
    if ((blockIndex % 2) == 1)
        g_localData[linearIndex] += g_localData[k*blockIndex - 1];
    
    GroupMemoryBarrierWithGroupSync();
  }

  return g_localData[EXPOSURE_HISTOGRAM_SIZE-1];
}

groupshared uint g_firstBin;
groupshared uint g_lastBin;
groupshared uint g_currentBin;

float getHistogramWeight(uint index)
{
  if (!cb.useExposureCompensation)
  {
    return 1.0f;
  }

  const float position = 4.0f * histogramOffsetToNormalizedEV(float(index) + 0.5f);
  const uint left = min(uint(position), 3u);
  const float right = left == 3u ? cb.weightCurveEnd : cb.weightCurve[min(left + 1u, 3u)];
  return saturate(lerp(cb.weightCurve[left], right, position - float(left)));
}

float binCenterEV(uint index)
{
  return histogramOffsetToNormalizedEV(float(index) + 0.5f) * cb.evRange + cb.evMinValue;
}

float adaptExposure(float sceneEV, float previousExposure, out float currentEV, out float targetEV)
{
  if (cb.averageMode != ExposureAverageMode::Trimmed)
  {
    // Keep the original mid-gray calibration and linear adaptation for Mean and Median.
    const float middleGrey = 0.18f;
    const float target = middleGrey / max(0.001f, calcEV100Luminance(sceneEV) * (1.0f - middleGrey));
    const float blend = 1.0f - exp2(-cb.autoExposureSpeed * cb.deltaTimeSeconds);
    targetEV = sceneEV;
    currentEV = sceneEV;
    return cb.resetState ? target : lerp(previousExposure, target, blend);
  }

  // Upscalers consume a linear multiplier. Recover the adaptation state in stops.
  const float referenceEV = calcLuminanceEV100(cb.keyValue);
  currentEV = referenceEV - log2(previousExposure);
  const float offset = (sceneEV - cb.softLimitCenterEV) / cb.softLimitRangeEV;
  const float limitedEV = cb.softLimitCenterEV + cb.softLimitRangeEV * tanh(offset);
  targetEV = lerp(referenceEV, limitedEV, cb.adaptationStrength);
  const float delta = targetEV - currentEV;

  if (cb.resetState || cb.adaptationStrength == 0.0f ||
      (cb.cutSnapThresholdEV > 0.0f && abs(delta) > cb.cutSnapThresholdEV))
  {
    currentEV = targetEV;
  }
  else if (abs(delta) > cb.deadbandEV)
  {
    // A brighter scene requires a darker image.
    const float tau = delta > 0.0f ? cb.tauDarken : cb.tauBrighten;
    currentEV = lerp(currentEV, targetEV, 1.0f - exp(-cb.deltaTimeSeconds / tau));
  }
  else
  {
    return previousExposure;
  }

  return exp2(referenceEV - currentEV);
}

[shader("compute")]
[numthreads(EXPOSURE_HISTOGRAM_SIZE, 1, 1)]
void main(uint index : SV_GroupIndex)
{
  const float weight = getHistogramWeight(index);
  const float count = float(InOutHistogram[index]) * weight;
  InOutHistogram[index] = 0;

  if (index == 0)
  {
    g_firstBin = EXPOSURE_HISTOGRAM_SIZE;
    g_lastBin = 0;
    g_currentBin = EXPOSURE_HISTOGRAM_SIZE;
  }

  // Exclude the black bin from both the CDF and its normalization.
  const float total = computePrefixSum(index == 0 ? 0.0f : count, index);
  const float begin = g_localData[max(1u, index) - 1u];
  const float end = g_localData[index];
  const float low = total * cb.lowPercentile;
  const float high = total * cb.highPercentile;

  // Include the fraction of each bin inside the percentile window.
  float take = max(0.0f, min(end, high) - max(begin, low));
  float retained = high - low;
  if (cb.averageMode == ExposureAverageMode::Median)
  {
    const float halfway = total * 0.5f;
    take = begin <= halfway && end > halfway ? 1.0f : 0.0f;
    retained = 1.0f;
  }

  if ((cb.writeDebugStats || cb.debugMode) && take > 0.0f)
  {
    InterlockedMin(g_firstBin, index);
    InterlockedMax(g_lastBin, index);
  }

  const float weightedSum = computePrefixSum(take * binCenterEV(index), index);
  if (index == 0)
  {
    const float previous = OutExposure[0];
    AutoExposureDebugStats stats = (AutoExposureDebugStats)0;
    stats.exposure = previous;

    // On a black frame or a zero-weight curve there is no new target.
    if (total > 0.0f && retained > 0.0f)
    {
      stats.sceneEV = weightedSum / retained;
      stats.exposure = adaptExposure(stats.sceneEV, previous, stats.currentEV, stats.targetEV);
      OutExposure[0] = stats.exposure;
      stats.valid = 1;
      if (cb.debugMode)
      {
        g_currentBin = uint(normalizedEVToHistogramOffset((stats.currentEV - cb.evMinValue) / cb.evRange));
      }
    }
    else if (cb.averageMode == ExposureAverageMode::Trimmed && cb.adaptationStrength == 0.0f)
    {
      OutExposure[0] = 1.0f;
    }

    if (cb.writeDebugStats)
    {
      if (stats.valid)
      {
        stats.trimmedFraction = retained / total;
        stats.loPercentileEV = binCenterEV(g_firstBin);
        stats.hiPercentileEV = binCenterEV(g_lastBin);
      }
      OutDebugStats[0] = stats;
    }
  }

  if (cb.debugMode)
  {
    GroupMemoryBarrierWithGroupSync();
    uint width;
    uint height;
    DebugView.GetDimensions(width, height);
    if (index < width && height)
    {
      const float bar = count / (10000.0f * float(cb.weightScale));
      const bool edge = cb.averageMode == ExposureAverageMode::Trimmed && g_lastBin && (index == g_firstBin || index == g_lastBin);
      const float blue = cb.useExposureCompensation ? weight : (edge ? 1.0f : 0.0f);
      DebugView[uint2(index, 0)] = float4(bar, index == g_currentBin ? 1.0f : 0.0f, blue, 1.0f);
    }
  }
}
