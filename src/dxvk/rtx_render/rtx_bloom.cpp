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
#include "rtx_context.h"
#include "rtx_bloom.h"
#include "rtx_dusklight_bloom.h"
#include "dxvk_device.h"
#include "dxvk_scoped_annotation.h"
#include "rtx_render/rtx_shader_manager.h"
#include "rtx/pass/bloom/bloom.h"
#include "rtx/pass/bloom/dusklight_bloom.h"
#include "rtx/pass/bloom/dusklight_fog.h"

#include <algorithm>
#include <cmath>
#include <rtx_shaders/bloom_downsample.h>
#include <rtx_shaders/bloom_upsample.h>
#include <rtx_shaders/bloom_composite.h>
#include <rtx_shaders/dusklight_bloom_extract.h>
#include <rtx_shaders/dusklight_bloom.h>
#include <rtx_shaders/dusklight_fog.h>
#include "rtx_imgui.h"

namespace dxvk {
  // Defined within an unnamed namespace to ensure unique definition across binary
  namespace {
    class BloomDownsampleShader : public ManagedShader
    {
      SHADER_SOURCE(BloomDownsampleShader, VK_SHADER_STAGE_COMPUTE_BIT, bloom_downsample)

      PUSH_CONSTANTS(BloomDownsampleArgs)

      BEGIN_PARAMETER()
        SAMPLER2D(BLOOM_DOWNSAMPLE_INPUT)
      RW_TEXTURE2D(BLOOM_DOWNSAMPLE_OUTPUT)
      END_PARAMETER()
    };

    PREWARM_SHADER_PIPELINE(BloomDownsampleShader);

    class BloomUpsampleShader : public ManagedShader
    {
      SHADER_SOURCE(BloomUpsampleShader, VK_SHADER_STAGE_COMPUTE_BIT, bloom_upsample)

      PUSH_CONSTANTS(BloomUpsampleArgs)

      BEGIN_PARAMETER()
        SAMPLER2D(BLOOM_UPSAMPLE_INPUT)
        RW_TEXTURE2D(BLOOM_UPSAMPLE_OUTPUT)
      END_PARAMETER()
    };

    PREWARM_SHADER_PIPELINE(BloomUpsampleShader);

    class CompositeShader : public ManagedShader
    {
      SHADER_SOURCE(CompositeShader, VK_SHADER_STAGE_COMPUTE_BIT, bloom_composite)

      PUSH_CONSTANTS(BloomCompositeArgs)

      BEGIN_PARAMETER()
        RW_TEXTURE2D(BLOOM_COMPOSITE_COLOR_INPUT_OUTPUT)
        SAMPLER2D(BLOOM_COMPOSITE_BLOOM)
      END_PARAMETER()
    };

    PREWARM_SHADER_PIPELINE(CompositeShader);

    class DusklightBloomExtractShader : public ManagedShader {
      SHADER_SOURCE(DusklightBloomExtractShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_bloom_extract)
      PUSH_CONSTANTS(DusklightBloomExtractArgs)
      BEGIN_PARAMETER()
        TEXTURE2D(DUSKLIGHT_BLOOM_INPUT)
        RW_TEXTURE2D(DUSKLIGHT_BLOOM_OUTPUT)
      END_PARAMETER()
    };
    PREWARM_SHADER_PIPELINE(DusklightBloomExtractShader);

    class DusklightBloomShader : public ManagedShader {
      SHADER_SOURCE(DusklightBloomShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_bloom)
      PUSH_CONSTANTS(DusklightBloomArgs)
      BEGIN_PARAMETER()
        SAMPLER2D(DUSKLIGHT_BLOOM_INPUT)
        RW_TEXTURE2D(DUSKLIGHT_BLOOM_OUTPUT)
      END_PARAMETER()
    };
    PREWARM_SHADER_PIPELINE(DusklightBloomShader);

    class DusklightFogShader : public ManagedShader {
      SHADER_SOURCE(DusklightFogShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_fog)
      PUSH_CONSTANTS(DusklightFogArgs)
      BEGIN_PARAMETER()
        SAMPLER2D(DUSKLIGHT_FOG_MASK)
        RW_TEXTURE2D(DUSKLIGHT_FOG_SCENE)
        TEXTURE2D(DUSKLIGHT_FOG_MOTION)
        SAMPLER2D(DUSKLIGHT_FOG_PREVIOUS)
        RW_TEXTURE2D(DUSKLIGHT_FOG_NEXT)
      END_PARAMETER()
    };
    PREWARM_SHADER_PIPELINE(DusklightFogShader);
  }
  
  DxvkBloom::DxvkBloom(DxvkDevice* device): RtxPass(device), m_vkd(device->vkd()) {
  }
  
  DxvkBloom::~DxvkBloom()  {
  }

  void DxvkBloom::showImguiSettings() {
    ImGui::Indent();
    RemixGui::Checkbox("Bloom Enabled", &enableObject());
    ImGui::Indent();
    RemixGui::DragFloat("Intensity##bloom", &burnIntensityObject(), 0.05f, 0.f, 5.f, "%.2f");
    RemixGui::DragFloat("Threshold##bloom", &luminanceThresholdObject(), 0.05f, 0.f, 100.f, "%.2f");
    RemixGui::SliderInt("Radius##bloom", &stepsObject(), 4, MaxBloomSteps);
    ImGui::Unindent();
    ImGui::Unindent();
  }

  void DxvkBloom::dispatch(Rc<RtxContext> ctx, 
                           Rc<DxvkSampler> linearSampler,
                           const Resources::Resource& inOutColorBuffer) {
    ScopedGpuProfileZone(ctx, "Bloom");
    ctx->setFramePassStage(RtxFramePassStage::Bloom);

    ctx->setPushConstantBank(DxvkPushConstantBank::RTX);

    const Resources::Resource* res[] = {
      &inOutColorBuffer,
      &m_bloomBuffer[0],
      &m_bloomBuffer[1],
      &m_bloomBuffer[2],
      &m_bloomBuffer[3],
      &m_bloomBuffer[4],
      &m_bloomBuffer[5],
      &m_bloomBuffer[6],
      &m_bloomBuffer[7],
    };
    static_assert(MaxBloomSteps == std::size(res) - 1);

    const int bloomDepth = std::clamp(steps(), 1, MaxBloomSteps);

    for (int i = 0; i < bloomDepth; i++) {
      dispatchDownsampleStep(ctx, linearSampler, *res[i], *res[i + 1], i == 0);
    }

    for (int i = bloomDepth; i > 1; i--) {
      dispatchUpsampleStep(ctx, linearSampler, *res[i], *res[i - 1]);
    }

    dispatchComposite(ctx, linearSampler, inOutColorBuffer, m_bloomBuffer[0]);
  }

  void DxvkBloom::dispatchDownsampleStep(
    Rc<DxvkContext> ctx,
    const Rc<DxvkSampler>& linearSampler,
    const Resources::Resource& inputBuffer,
    const Resources::Resource& outputBuffer,
    bool initial) {
    ScopedGpuProfileZone(ctx, "Bloom Downsample");

    const VkExtent3D inputSize = inputBuffer.image->info().extent;
    const VkExtent3D outputSize = outputBuffer.image->info().extent;

    // Prepare shader arguments
    BloomDownsampleArgs pushArgs = {};
    pushArgs.inputSizeInverse = { 1.0f / float(inputSize.width), 1.0f / float(inputSize.height) };
    pushArgs.downsampledOutputSize = { outputSize.width, outputSize.height };
    pushArgs.downsampledOutputSizeInverse = { 1.0f / float(outputSize.width), 1.0f / float(outputSize.height) };
    pushArgs.threshold = initial ? std::max(0.01f, luminanceThreshold()) : -1;
    ctx->pushConstants(0, sizeof(pushArgs), &pushArgs);

    const VkExtent3D workgroups = util::computeBlockCount(outputSize, VkExtent3D{ 16, 16, 1 });

    ctx->bindResourceView(BLOOM_DOWNSAMPLE_INPUT, inputBuffer.view, nullptr);
    ctx->bindResourceSampler(BLOOM_DOWNSAMPLE_INPUT, linearSampler);
    ctx->bindResourceView(BLOOM_DOWNSAMPLE_OUTPUT, outputBuffer.view, nullptr);
    ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, BloomDownsampleShader::getShader());
    ctx->dispatch(workgroups.width, workgroups.height, workgroups.depth);
  }

  void DxvkBloom::dispatchUpsampleStep(
    Rc<DxvkContext> ctx,
    const Rc<DxvkSampler>& linearSampler,
    const Resources::Resource& inputBuffer,
    const Resources::Resource& outputBuffer) {
    ScopedGpuProfileZone(ctx, "Bloom Upsample");

    VkExtent3D inputSize = inputBuffer.image->info().extent;
    VkExtent3D outputSize = outputBuffer.image->info().extent;

    // Prepare shader arguments
    BloomUpsampleArgs pushArgs = {};
    pushArgs.inputSizeInverse = { 1.f / float(inputSize.width), 1.f / float(inputSize.height) };
    pushArgs.upsampledOutputSize = { outputSize.width, outputSize.height };
    pushArgs.upsampledOutputSizeInverse = { 1.f / float(outputSize.width), 1.f / float(outputSize.height) };

    ctx->pushConstants(0, sizeof(pushArgs), &pushArgs);

    VkExtent3D workgroups = util::computeBlockCount(outputSize, VkExtent3D{ 16, 16, 1 });

    ctx->bindResourceView(BLOOM_UPSAMPLE_INPUT, inputBuffer.view, nullptr);
    ctx->bindResourceSampler(BLOOM_UPSAMPLE_INPUT, linearSampler);
    ctx->bindResourceView(BLOOM_UPSAMPLE_OUTPUT, outputBuffer.view, nullptr);
    ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, BloomUpsampleShader::getShader());
    ctx->dispatch(workgroups.width, workgroups.height, workgroups.depth);
  }

  void DxvkBloom::dispatchComposite(
    Rc<DxvkContext> ctx,
    const Rc<DxvkSampler> &linearSampler,
    const Resources::Resource& inOutColorBuffer,
    const Resources::Resource& bloomBuffer)
  {
    ScopedGpuProfileZone(ctx, "Composite");

    VkExtent3D outputSize = inOutColorBuffer.image->info().extent;

    // Prepare shader arguments
    BloomCompositeArgs pushArgs = {};
    pushArgs.imageSize = { outputSize.width, outputSize.height };
    pushArgs.imageSizeInverse = { 1.f / float(outputSize.width), 1.f / float(outputSize.height) };
    pushArgs.intensity = 0.01f * std::max(burnIntensity(), 0.0f);
    ctx->pushConstants(0, sizeof(pushArgs), &pushArgs);

    VkExtent3D workgroups = util::computeBlockCount(outputSize, VkExtent3D{ 16 , 16, 1 });

    ctx->bindResourceView(BLOOM_COMPOSITE_COLOR_INPUT_OUTPUT, inOutColorBuffer.view, nullptr);
    ctx->bindResourceView(BLOOM_COMPOSITE_BLOOM, bloomBuffer.view, nullptr);
    ctx->bindResourceSampler(BLOOM_COMPOSITE_BLOOM, linearSampler);
    ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, CompositeShader::getShader());
    ctx->dispatch(workgroups.width, workgroups.height, workgroups.depth);
  }

  void DxvkBloom::releaseFogHistory() {
    for (auto& image : m_fogHistory)
      image.reset();
    m_fogInputExtent = {};
  }

  void DxvkBloom::dispatchDusklight(
    Rc<RtxContext> ctx,
    Rc<DxvkSampler> linearSampler,
    const Resources::Resource& inOutColorBuffer,
    const Resources::RaytracingOutput& rtOutput,
    const DusklightBloomState& state,
    bool temporalFog, bool resetHistory) {
    ctx->setPushConstantBank(DxvkPushConstantBank::RTX);
    const VkExtent3D target = inOutColorBuffer.image->info().extent;
    const bool dusk = state.getMode() == DusklightBloomMode::Dusk;
    DusklightBloomArgs args = {};
    args.dusk = dusk;
    args.glow = state.glowEnabled();
    args.softBlend = state.soft();
    args.blendRGBA = state.blendRGBA;
    args.monoRGBA = state.monoRGBA;

    auto filter = [&](uint32_t operation, const Resources::Resource& src,
                      const Resources::Resource& dst, float weight = 0.f) {
      const VkExtent3D extent = dst.image->info().extent;
      args.outputSize = { extent.width, extent.height };
      args.operation = operation;
      args.weight = weight;
      ctx->pushConstants(0, sizeof(args), &args);
      ctx->bindResourceView(DUSKLIGHT_BLOOM_INPUT, src.view, nullptr);
      ctx->bindResourceSampler(DUSKLIGHT_BLOOM_INPUT, linearSampler);
      ctx->bindResourceView(DUSKLIGHT_BLOOM_OUTPUT, dst.view, nullptr);
      ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, DusklightBloomShader::getShader());
      const auto groups = util::computeBlockCount(extent, VkExtent3D{ 16, 16, 1 });
      ctx->dispatch(groups.width, groups.height, 1);
    };

    // Fog influences the image used for bright-pass extraction, even in
    // scenes where the game has disabled glow or requested only a mono wash.
    const auto& fog = rtOutput.m_dusklightFog;
    if (fog.isValid()) {
      ScopedGpuProfileZone(ctx, "Dusklight GX fog");
      const auto input = fog.image->info().extent;
      const uint32_t frame = ctx->getDevice()->getCurrentFrameId();
      const uint32_t next = frame & 1u;
      DusklightFogArgs resolve = {};
      resolve.inputSize = { input.width, input.height };
      resolve.outputSize = { target.width, target.height };
      resolve.temporal = temporalFog;
      if (temporalFog) {
        const auto& camera = ctx->getSceneManager().getCamera();
        float jitter[2];
        camera.getJittering(jitter);
        resolve.jitter = { jitter[0], jitter[1] };
        if (!m_fogHistory[0].isValid() || !(m_fogHistory[0].image->info().extent == target)) {
          Rc<DxvkContext> deviceCtx = ctx;
          for (auto& image : m_fogHistory)
            image = Resources::createImageResource(deviceCtx, "Dusklight fog history", target, VK_FORMAT_R8G8B8A8_UNORM);
          resetHistory = true;
        }
        resolve.historyValid = !resetHistory && !camera.isCameraCut() &&
          m_fogFrame + 1u == frame && m_fogInputExtent == input;
        m_fogFrame = frame;
        m_fogInputExtent = input;
      }
      ctx->pushConstants(0, sizeof(resolve), &resolve);
      ctx->bindResourceView(DUSKLIGHT_FOG_MASK, fog.view, nullptr);
      ctx->bindResourceSampler(DUSKLIGHT_FOG_MASK, linearSampler);
      ctx->bindResourceView(DUSKLIGHT_FOG_SCENE, inOutColorBuffer.view, nullptr);
      ctx->bindResourceView(DUSKLIGHT_FOG_MOTION, rtOutput.m_primaryScreenSpaceMotionVector.view, nullptr);
      ctx->bindResourceView(DUSKLIGHT_FOG_PREVIOUS, m_fogHistory[next ^ 1u].view, nullptr);
      ctx->bindResourceSampler(DUSKLIGHT_FOG_PREVIOUS, linearSampler);
      ctx->bindResourceView(DUSKLIGHT_FOG_NEXT, m_fogHistory[next].view, nullptr);
      ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, DusklightFogShader::getShader());
      const auto groups = util::computeBlockCount(target, VkExtent3D{ 16, 16, 1 });
      ctx->dispatch(groups.width, groups.height, 1);
    }
    if (!state.needsComposite())
      return;

    ScopedGpuProfileZone(ctx, "Dusklight Bloom");
    if (args.glow) {
      // Anchor the two filters to GC and 1080p Dusk respectively. Keep the
      // full scene sharp and the halo footprint independent of upscaling.
      const float aspect = float(target.width) / float(target.height);
      const uint32_t referenceHeight = dusk ? 1080u : 448u;
      const uint32_t seedHeight = referenceHeight / 2;
      const uint32_t seedWidth = std::clamp(uint32_t(std::round(seedHeight * aspect)), 1u, 8192u);
      const uint32_t levels = dusk ? DuskLevels : 2u;
      if (!m_gameSeed.isValid() || m_gameSeed.image->info().extent.width != seedWidth ||
          m_gameSeed.image->info().extent.height != seedHeight) {
        Rc<DxvkContext> deviceCtx = ctx;
        VkExtent3D extent{ seedWidth, seedHeight, 1 };
        auto allocate = [&](const char* name) {
          return Resources::createImageResource(deviceCtx, name, extent, VK_FORMAT_R16G16B16A16_SFLOAT);
        };
        m_gameSeed = allocate("Dusklight bloom seed");
        for (uint32_t i = 0; i < DuskLevels; ++i) {
          extent.width = std::max(1u, extent.width / 2);
          extent.height /= 2;
          m_gameDown[i] = i < levels ? allocate("Dusklight bloom reduction") : Resources::Resource{};
          // Classic's second ring writes directly back over the first.
          m_gameRing[i] = (dusk || i == 0) ? allocate("Dusklight bloom ring") : Resources::Resource{};
        }
      }

      DusklightBloomExtractArgs extract = {};
      extract.sourceSize = { target.width, target.height };
      extract.seedSize = { seedWidth, seedHeight };
      extract.threshold = float(state.params & 255u) / 255.f;
      ctx->pushConstants(0, sizeof(extract), &extract);
      ctx->bindResourceView(DUSKLIGHT_BLOOM_INPUT, inOutColorBuffer.view, nullptr);
      ctx->bindResourceView(DUSKLIGHT_BLOOM_OUTPUT, m_gameSeed.view, nullptr);
      ctx->bindShader(VK_SHADER_STAGE_COMPUTE_BIT, DusklightBloomExtractShader::getShader());
      ctx->dispatch(util::ceilDivide(seedWidth, 8u), util::ceilDivide(seedHeight, 8u), 1);

      const float radius = float((state.params >> 8) & 255u) * (448.f / float(referenceHeight)) / 6400.f;
      args.radius = { radius * (608.f / 448.f) / aspect, radius };
      const float density = float((state.params >> 16) & 255u);
      args.gain = dusk
        ? std::floor(255.f * std::pow(16.f * density / 255.f, 0.2f) / 8.f) / 255.f
        : density / 255.f;

      for (uint32_t i = 0; i < levels; ++i) {
        filter(kBloomReduce, i == 0 ? m_gameSeed : m_gameRing[i - 1], m_gameDown[i]);
        if (!dusk && i == 1) {
          filter(kBloomClassicMix, m_gameDown[i], m_gameRing[0], std::floor(64.f * state.multiplier) / 255.f);
        } else {
          filter(kBloomRing, m_gameDown[i], m_gameRing[i]);
        }
      }

      if (dusk) {
        // The port applies the user multiplier to the return path only.
        for (uint32_t i = DuskLevels - 1; i > 0; --i) {
          const float weight = std::pow(0.25f * state.multiplier, 1.f / float(i + 1));
          filter(kBloomDuskAdd, m_gameRing[i], m_gameRing[i - 1], std::floor(255.f * weight) / 255.f);
        }
      }
    }

    // A mono-only frame needs no pyramid. DXVK supplies a dummy descriptor
    // if the ring does not exist and the shader skips sampling it.
    filter(kBloomCompose, m_gameRing[0], inOutColorBuffer);
  }

  void DxvkBloom::createTargetResource(Rc<DxvkContext>& ctx, const VkExtent3D& targetExtent) {
    for (uint32_t i = 0; i < std::size(m_bloomBuffer); i++) {
      const uint32_t divisor = (1U << (i + 1));

      m_bloomBuffer[i] = Resources::createImageResource(
        ctx,
        "bloom buffer",
        {
          util::ceilDivide(targetExtent.width, divisor),
          util::ceilDivide(targetExtent.height, divisor),
          1
        },
        VK_FORMAT_R16G16B16A16_SFLOAT);
    }
  }

  void DxvkBloom::releaseTargetResource() {
    releaseFogHistory();
    for (auto& i : m_bloomBuffer) {
      i.reset();
    }
  }

  bool DxvkBloom::isEnabled() const {
    return enable() && burnIntensity() > 0.f;
  }
}
