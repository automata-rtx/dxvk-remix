/*
* Copyright (c) 2023-2026, NVIDIA CORPORATION. All rights reserved.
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

#include <rtx_shaders/auto_exposure.h>
#include <rtx_shaders/auto_exposure_histogram.h>

#include "rtx_auto_exposure.h"
#include "dxvk_device.h"
#include "dxvk_scoped_annotation.h"
#include "rtx.h"
#include "rtx_context.h"
#include "rtx_imgui.h"
#include "rtx_render/rtx_debug_view.h"
#include "rtx_render/rtx_shader_manager.h"
#include "rtx/utility/debug_view_indices.h"

static_assert(EXPOSURE_HISTOGRAM_SIZE == 16 * 16);
static_assert(sizeof(ToneMappingAutoExposureArgs) == 112);
static_assert(sizeof(AutoExposureDebugStats) == 32);

namespace dxvk {
  // Defined within an unnamed namespace to ensure unique definition across binary
  namespace {
    class AutoExposureHistogramShader : public ManagedShader {
      SHADER_SOURCE(AutoExposureHistogramShader, VK_SHADER_STAGE_COMPUTE_BIT, auto_exposure_histogram)

      PUSH_CONSTANTS(ToneMappingAutoExposureArgs)

      BEGIN_PARAMETER()
        RW_TEXTURE2D(AUTO_EXPOSURE_COLOR_INPUT)
        RW_TEXTURE1D(AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT)
      END_PARAMETER()
    };

    PREWARM_SHADER_PIPELINE(AutoExposureHistogramShader);

    class AutoExposureShader : public ManagedShader
    {
      SHADER_SOURCE(AutoExposureShader, VK_SHADER_STAGE_COMPUTE_BIT, auto_exposure)

      PUSH_CONSTANTS(ToneMappingAutoExposureArgs)

      BEGIN_PARAMETER()
        RW_TEXTURE1D(AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT)
        RW_TEXTURE1D(AUTO_EXPOSURE_EXPOSURE_INPUT_OUTPUT)
        RW_TEXTURE2D(AUTO_EXPOSURE_DEBUG_VIEW_OUTPUT)
        RW_STRUCTURED_BUFFER(AUTO_EXPOSURE_DEBUG_STATS_OUTPUT)
      END_PARAMETER()
    };

    PREWARM_SHADER_PIPELINE(AutoExposureShader);
  }
  
  DxvkAutoExposure::DxvkAutoExposure(DxvkDevice* device)
  : CommonDeviceObject(device) {
  }

  DxvkAutoExposure::~DxvkAutoExposure() = default;

  bool DxvkAutoExposure::prepareReadout() {
    if (!m_requestReadout.exchange(false)) {
      return false;
    }

    if (m_readout == nullptr) {
      DxvkBufferCreateInfo info = {};
      info.size = sizeof(AutoExposureDebugStats);
      info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
      info.stages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT;
      info.access = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
      m_readout = device()->createBuffer(info, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                        DxvkMemoryStats::Category::RTXBuffer, "Auto Exposure Readout");
    } else {
      // Skip samples while the GPU still owns the previous result.
      if (m_readout->isInUse()) {
        return false;
      }
      std::lock_guard lock(m_readoutMutex);
      m_stats = *static_cast<const AutoExposureDebugStats*>(m_readout->mapPtr(0));
    }
    return true;
  }

  void DxvkAutoExposure::showReadout() {
    if (!ImGui::CollapsingHeader("Exposure Readout")) {
      return;
    }

    m_requestReadout = true;
    AutoExposureDebugStats stats;
    {
      std::lock_guard lock(m_readoutMutex);
      stats = m_stats;
    }
    if (stats.valid) {
      ImGui::Text("Scene EV100   %8.3f", stats.sceneEV);
      ImGui::Text("Target EV100  %8.3f", stats.targetEV);
      ImGui::Text("Current EV100 %8.3f", stats.currentEV);
      ImGui::Text("Exposure      %8.4fx", stats.exposure);
      ImGui::Text("Metered range %.2f to %.2f EV100", stats.loPercentileEV, stats.hiPercentileEV);
      ImGui::Text("Retained weight %.1f%%", stats.trimmedFraction * 100.0f);
    } else {
      ImGui::TextUnformatted("Waiting for a non-black sample...");
    }
  }

  void DxvkAutoExposure::showImguiSettings() {
    RemixGui::Checkbox("Eye Adaptation", &enabledObject());
    if (enabled()) {
      ImGui::Indent();
      RemixGui::Combo("Average Mode", &exposureAverageModeObject(), "Mean\0Median\0Trimmed");
      const bool trimmed = exposureAverageMode() == ExposureAverageMode::Trimmed;
      if (trimmed) {
        RemixGui::DragFloat("Key Value (mid-gray)", &keyValueObject(), 0.005f, 0.02f, 0.60f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Adaptation Strength", &adaptationStrengthObject(), 0.01f, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Histogram Low Percentile", &histogramLowPercentileObject(), 0.005f, 0.f, 0.9f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Histogram High Percentile", &histogramHighPercentileObject(), 0.005f, std::max(0.5f, histogramLowPercentile() + 0.01f), 1.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Soft Limit Center (EV100)", &softLimitCenterEVObject(), 0.05f, -8.f, 16.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Soft Limit Range (EV)", &softLimitRangeEVObject(), 0.05f, 0.5f, 16.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Brightening Time (s)", &tauBrightenObject(), 0.01f, 0.05f, 4.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Darkening Time (s)", &tauDarkenObject(), 0.01f, 0.02f, 2.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Deadband (EV)", &deadbandEVObject(), 0.005f, 0.f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Cut Snap Threshold (EV)", &cutSnapThresholdEVObject(), 0.1f, 0.f, 20.f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        showReadout();
      } else {
        RemixGui::DragFloat("Adaptation Speed", &autoExposureSpeedObject(), 0.001f, 0.f, 100.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        RemixGui::DragFloat("Min (EV100)", &evMinValueObject(), 0.01f, -24.f, 24.f);
        RemixGui::DragFloat("Max (EV100)", &evMaxValueObject(), 0.01f, -24.f, 24.f);
      }

      RemixGui::Checkbox("Center Weighted Metering", &exposureCenterMeteringEnabledObject());
      ImGui::BeginDisabled(!exposureCenterMeteringEnabled());
      RemixGui::DragFloat("Center Metering Size", &centerMeteringSizeObject(), 0.01f, 0.01f, 1.0f);
      ImGui::EndDisabled();

      RemixGui::Checkbox("Exposure Compensation", &useExposureCompensationObject());

      if (useExposureCompensation()) {
        ImGui::Indent();
        const uint32_t kNumPoints = 5;
        dxvk::RtxOption<float>* splineOptions[] = {
          &exposureWeightCurve0,
          &exposureWeightCurve1,
          &exposureWeightCurve2,
          &exposureWeightCurve3,
          &exposureWeightCurve4
        };
        float splineValues[kNumPoints];
        for (uint32_t i = 0; i < kNumPoints; i++) {
          splineValues[i] = splineOptions[i]->get();
        }
        ImGui::PlotLines("##AE-Spline", splineValues, kNumPoints, 0, "", 0.0f, 1.0f, ImVec2(0, 150.0f));

        const float minEV = trimmed ? EXPOSURE_HISTOGRAM_MIN_EV100 : evMinValue();
        const float maxEV = trimmed ? EXPOSURE_HISTOGRAM_MAX_EV100 : evMaxValue();
        ImGui::Columns(kNumPoints, "splineControls");
        for (uint32_t i = 0; i < kNumPoints; i++) {
          ImGui::SetColumnWidth(i, 45);
          ImGui::PushID(int(i));
          if (ImGui::VSliderFloat("##Weight", ImVec2(25, 72), &splineValues[i], 0.f, 1.f, "")) {
            splineOptions[i]->setDeferred(splineValues[i]);
          }
          ImGui::PopID();

          ImGui::Text("%.1f EV", Lerp(minEV, maxEV, float(i) / (kNumPoints - 1)));
          ImGui::NextColumn();
        }
        ImGui::Columns(1);

        if (ImGui::Button("Reset")) {
          for (auto* pOption : splineOptions) {
            pOption->setDeferred(1.f);
          }
        }
        ImGui::Unindent();
      }

      RemixGui::Separator();
      ImGui::Unindent();
    }
  }

  void DxvkAutoExposure::createResources(Rc<DxvkContext> ctx) {
    if (m_exposure.image != nullptr) {
      return;
    }

    DxvkImageCreateInfo desc;
    desc.type = VK_IMAGE_TYPE_1D;
    desc.flags = 0;
    desc.sampleCount = VK_SAMPLE_COUNT_1_BIT;
    desc.numLayers = 1;
    desc.mipLevels = 1;
    desc.stages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    desc.access = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    desc.tiling = VK_IMAGE_TILING_OPTIMAL;
    desc.layout = VK_IMAGE_LAYOUT_UNDEFINED;

    DxvkImageViewCreateInfo viewInfo;
    viewInfo.type = VK_IMAGE_VIEW_TYPE_1D;
    viewInfo.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.minLevel = 0;
    viewInfo.numLevels = 1;
    viewInfo.minLayer = 0;
    viewInfo.numLayers = 1;

    desc.extent = VkExtent3D{ 1, 1, 1 };

    viewInfo.format = desc.format = VK_FORMAT_R32_SFLOAT;
    viewInfo.usage = desc.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    m_exposure.image = device()->createImage(desc, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, DxvkMemoryStats::Category::RTXRenderTarget, "autoexposure");
    m_exposure.view = device()->createImageView(m_exposure.image, viewInfo);
    ctx->changeImageLayout(m_exposure.image, VK_IMAGE_LAYOUT_GENERAL);

    desc.extent = VkExtent3D { EXPOSURE_HISTOGRAM_SIZE, 1, 1 };
    viewInfo.format = desc.format = VK_FORMAT_R32_UINT;
    viewInfo.usage = desc.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    m_exposureHistogram.image = device()->createImage(desc, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, DxvkMemoryStats::Category::RTXRenderTarget, "autoexposure histogram");
    m_exposureHistogram.view = device()->createImageView(m_exposureHistogram.image, viewInfo);
    ctx->changeImageLayout(m_exposureHistogram.image, VK_IMAGE_LAYOUT_GENERAL);

    // Upscalers can sample the exposure texture before the first metering dispatch.
    const VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    ctx->clearColorImage(m_exposure.image, VkClearColorValue { 1.0f }, range);
    ctx->clearColorImage(m_exposureHistogram.image, VkClearColorValue {}, range);
  }

  void DxvkAutoExposure::dispatch(
    Rc<DxvkContext> ctx,
    const Resources::RaytracingOutput& rtOutput,
    const float frameTimeMilliseconds,
    bool resetHistory) {

    ScopedGpuProfileZone(ctx, "Auto Exposure");
    createResources(ctx);

    if (!enabled()) {
      if (!m_resetState) {
        const VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        ctx->clearColorImage(m_exposure.image, VkClearColorValue { 1.0f }, range);
      }
      m_resetState = true;
      return;
    }

    ctx->setPushConstantBank(DxvkPushConstantBank::RTX);

    // Advance adaptation even when deterministic mode supplies a zero frame delta.
    const float fallbackMs = RtxOptions::timeDeltaBetweenFrames() > 0.f ? RtxOptions::timeDeltaBetweenFrames() : 16.6f;
    const float effectiveFrameTimeMs = frameTimeMilliseconds > 0.0f ? frameTimeMilliseconds : fallbackMs;
    const auto extent = rtOutput.m_finalOutputExtent;
    const bool trimmed = exposureAverageMode() == ExposureAverageMode::Trimmed;
    DebugView& debugView = ctx->getDevice()->getCommon()->metaDebugView();

    ToneMappingAutoExposureArgs args = {};
    args.averageMode = exposureAverageMode();
    args.resetState = m_resetState || resetHistory || args.averageMode != m_previousMode;
    args.deltaTimeSeconds = 0.001f * effectiveFrameTimeMs;
    args.autoExposureSpeed = std::max(autoExposureSpeed(), 0.f);
    args.evMinValue = trimmed ? EXPOSURE_HISTOGRAM_MIN_EV100 : std::clamp(evMinValue(), -24.f, 24.f);
    const float maxEV = trimmed ? EXPOSURE_HISTOGRAM_MAX_EV100 : std::clamp(evMaxValue(), -24.f, 24.f);
    args.evRange = std::max(0.01f, maxEV - args.evMinValue);
    args.debugMode = debugView.debugViewIdx() == DEBUG_VIEW_EXPOSURE_HISTOGRAM;
    args.enableCenterMetering = exposureCenterMeteringEnabled();
    args.centerMeteringSize = centerMeteringSize();

    // A uniform frame may put every sample in the same uint32 bin.
    const uint64_t pixels = std::max<uint64_t>(1, uint64_t(extent.width) * extent.height);
    args.weightScale = uint32_t(std::clamp<uint64_t>(UINT32_MAX / pixels, 1, EXPOSURE_HISTOGRAM_WEIGHT_SCALE));
    args.useExposureCompensation = useExposureCompensation();
    args.weightCurve = Vector4(exposureWeightCurve0(), exposureWeightCurve1(), exposureWeightCurve2(), exposureWeightCurve3());
    args.weightCurveEnd = exposureWeightCurve4();
    args.lowPercentile = trimmed ? histogramLowPercentile() : 0.0f;
    args.highPercentile = trimmed ? std::max(histogramHighPercentile(), args.lowPercentile + 0.01f) : 1.0f;
    args.keyValue = keyValue();
    args.adaptationStrength = adaptationStrength();
    args.tauBrighten = tauBrighten();
    args.tauDarken = tauDarken();
    args.softLimitCenterEV = softLimitCenterEV();
    args.softLimitRangeEV = softLimitRangeEV();
    args.deadbandEV = deadbandEV();
    args.cutSnapThresholdEV = cutSnapThresholdEV();
    args.writeDebugStats = trimmed && prepareReadout();

    {
      ScopedGpuProfileZone(ctx, "Histogram");
      static_cast<RtxContext*>(ctx.ptr())->setFramePassStage(RtxFramePassStage::AutoExposure_Histogram);
      ctx->pushConstants(0, sizeof(args), &args);
      ctx->bindResourceView(AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT, m_exposureHistogram.view, nullptr);
      ctx->bindResourceView(AUTO_EXPOSURE_COLOR_INPUT, rtOutput.m_finalOutput.view(Resources::AccessType::Read), nullptr);
      ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AutoExposureHistogramShader::getShader());
      const VkExtent3D workgroups = util::computeBlockCount(extent, VkExtent3D { 16, 16, 1 });
      ctx->dispatch(workgroups.width, workgroups.height, workgroups.depth);
    }

    {
      ScopedGpuProfileZone(ctx, "Exposure");
      static_cast<RtxContext*>(ctx.ptr())->setFramePassStage(RtxFramePassStage::AutoExposure_Exposure);
      ctx->pushConstants(0, sizeof(args), &args);
      ctx->bindResourceView(AUTO_EXPOSURE_HISTOGRAM_INPUT_OUTPUT, m_exposureHistogram.view, nullptr);
      ctx->bindResourceView(AUTO_EXPOSURE_EXPOSURE_INPUT_OUTPUT, m_exposure.view, nullptr);
      ctx->bindResourceView(AUTO_EXPOSURE_DEBUG_VIEW_OUTPUT, debugView.getDebugOutput(), nullptr);
      ctx->bindResourceBuffer(AUTO_EXPOSURE_DEBUG_STATS_OUTPUT, args.writeDebugStats ? DxvkBufferSlice(m_readout) : DxvkBufferSlice());
      ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AutoExposureShader::getShader());
      ctx->dispatch(1, 1, 1);
      if (args.writeDebugStats) {
        ctx->emitMemoryBarrier(0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT,
                               VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
      }
    }

    m_previousMode = args.averageMode;
    m_resetState = false;
  }
}
