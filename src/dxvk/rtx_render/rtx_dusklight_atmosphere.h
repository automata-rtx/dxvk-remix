#pragma once

// Included by rtx_context.cpp. Keep the atmosphere independent of the
// raster sky targets so a mode change cannot feed last frame's HDR sky to GX.
#include "rtx_shader_manager.h"
#include <rtx_shaders/dusklight_atmo_trans.h>
#include <rtx_shaders/dusklight_atmo_multi.h>
#include <rtx_shaders/dusklight_atmo_view.h>
#include <rtx_shaders/dusklight_atmo_probe.h>
#include <rtx_shaders/dusklight_atmo_clouds.h>

namespace dxvk {
  namespace {
    struct AtmosphereViewArgs {
      Vector4 sky, inner, outer, sun, controls, layoutInfo;
    };
    struct AtmosphereProbeArgs {
      Vector4 top, bottom, shadow, sun, moon, weather, controls, layoutInfo;
    };
    static_assert(sizeof(AtmosphereViewArgs) == 96 && sizeof(AtmosphereProbeArgs) == 128);
    static_assert(offsetof(DusklightSkyClouds, quads) == 6152 && sizeof(DusklightCloudQuad) == 68);
    static_assert(sizeof(DusklightSkyClouds) <= 65536);

    class AtmosphereCloudShader : public ManagedShader {
      SHADER_SOURCE(AtmosphereCloudShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_atmo_clouds)
      BEGIN_PARAMETER()
        RW_TEXTURE2D(0)
        STRUCTURED_BUFFER(1)
      END_PARAMETER()
    };

    class AtmosphereTransShader : public ManagedShader {
      SHADER_SOURCE(AtmosphereTransShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_atmo_trans)
      BEGIN_PARAMETER()
        RW_TEXTURE2D(0)
      END_PARAMETER()
    };
    class AtmosphereMultiShader : public ManagedShader {
      SHADER_SOURCE(AtmosphereMultiShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_atmo_multi)
      BEGIN_PARAMETER()
        RW_TEXTURE2D(0)
        TEXTURE2D(1)
        SAMPLER(2)
      END_PARAMETER()
    };
    class AtmosphereViewShader : public ManagedShader {
      SHADER_SOURCE(AtmosphereViewShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_atmo_view)
      PUSH_CONSTANTS(AtmosphereViewArgs)
      BEGIN_PARAMETER()
        RW_TEXTURE2D(0)
        TEXTURE2D(1)
        SAMPLER(2)
        TEXTURE2D(3)
      END_PARAMETER()
    };
    class AtmosphereProbeShader : public ManagedShader {
      SHADER_SOURCE(AtmosphereProbeShader, VK_SHADER_STAGE_COMPUTE_BIT, dusklight_atmo_probe)
      PUSH_CONSTANTS(AtmosphereProbeArgs)
      BEGIN_PARAMETER()
        RW_TEXTURE2DARRAY(0)
        SAMPLER2D(1)
        SAMPLER2D(2)
      END_PARAMETER()
    };
  }

  void RtxContext::setDusklightPhysicalSky(const DusklightPhysicalSkyV1& sky, std::shared_ptr<const DusklightSkyClouds> clouds) {
    m_physicalSky = sky;
    m_physicalClouds = std::move(clouds);
    m_physicalSkyFrame = m_device->getCurrentFrameId();
  }

  const DusklightPhysicalSkyV1* RtxContext::physicalSky() const {
    return m_physicalSkyFrame == m_device->getCurrentFrameId() && m_physicalSky.sky[3] > 0.f
      ? &m_physicalSky : nullptr;
  }

  void RtxContext::renderPhysicalSky() {
    ScopedGpuProfileZone(this, "Dusklight Physical Sky");
    Rc<DxvkContext> ctx = this;
    constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
    constexpr uint32_t side = 512;
    const auto& sky = m_physicalSky;
    auto& resources = getResourceManager();
    auto clamp = resources.getSampler(VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    auto repeat = resources.getSampler(VK_FILTER_LINEAR, VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    setPushConstantBank(DxvkPushConstantBank::RTX);

    // Planet and scattering coefficients are invariant across rooms, time and weather.
    if (!m_atmosphereTransmittance.isValid()) {
      m_atmosphereTransmittance = Resources::createImageResource(ctx, "Atmosphere transmittance", {256,64,1}, format);
      m_atmosphereMultiple = Resources::createImageResource(ctx, "Atmosphere multiple scattering", {32,32,1}, format);
      m_atmosphereView = Resources::createImageResource(ctx, "Atmosphere view", {256,128,1}, format);
      m_atmosphereProbe = Resources::createImageResource(ctx, "Atmosphere probe", {side,side,1}, format,
        6, VK_IMAGE_TYPE_2D, VK_IMAGE_VIEW_TYPE_CUBE);
      m_atmosphereFaces = Resources::createImageView(ctx, m_atmosphereProbe.image, format, 6, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
      bindResourceView(0, m_atmosphereTransmittance.view, nullptr);
      bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AtmosphereTransShader::getShader());
      dispatch(32, 8, 1);
      bindResourceView(0, m_atmosphereMultiple.view, nullptr);
      bindResourceView(1, m_atmosphereTransmittance.view, nullptr);
      bindResourceSampler(2, clamp);
      bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AtmosphereMultiShader::getShader());
      dispatch(4, 4, 1);
    }

    const auto v = [](const float* p) { return Vector4(p[0], p[1], p[2], p[3]); };
    const bool drawClouds = m_physicalClouds && m_physicalClouds->count && sky.controls[2] > 0.f;
    if (drawClouds) {
      if (m_atmosphereCloudBuffer == nullptr) {
        m_atmosphereCloudMap = Resources::createImageResource(ctx, "Atmosphere cloud coverage", {1024,512,1}, format);
        DxvkBufferCreateInfo info = {};
        info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        info.stages = VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        info.access = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        info.size = sizeof(DusklightSkyClouds);
        m_atmosphereCloudBuffer = m_device->createBuffer(info, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
          DxvkMemoryStats::Category::RTXBuffer, "Dusklight cloud masks and placement");
      }
      const auto bytes = offsetof(DusklightSkyClouds, quads) + m_physicalClouds->count * sizeof(DusklightCloudQuad);
      ctx->writeToBuffer(m_atmosphereCloudBuffer, 0, bytes, m_physicalClouds.get());
      bindResourceView(0, m_atmosphereCloudMap.view, nullptr);
      bindResourceBuffer(1, DxvkBufferSlice(m_atmosphereCloudBuffer, 0, bytes));
      bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AtmosphereCloudShader::getShader());
      dispatch(128, 64, 1);
    }
    // A V2 sky with no active cards must never reuse the old map or procedural coverage.
    const Vector4 layoutInfo(m_physicalClouds ? 1.f : 0.f, m_physicalClouds ? m_physicalClouds->heightOffset : 0.f,
      drawClouds ? 1.f : 0.f, m_physicalClouds ? sky.bottom[3] : 0.f);
    const AtmosphereViewArgs view{v(sky.sky), v(sky.inner), v(sky.outer), v(sky.sun), v(sky.controls), layoutInfo};
    pushConstants(0, sizeof(view), &view);
    bindResourceView(0, m_atmosphereView.view, nullptr);
    bindResourceView(1, m_atmosphereTransmittance.view, nullptr);
    bindResourceSampler(2, clamp);
    bindResourceView(3, m_atmosphereMultiple.view, nullptr);
    bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AtmosphereViewShader::getShader());
    dispatch(32, 16, 1);

    const AtmosphereProbeArgs probe{v(sky.top), v(sky.bottom), v(sky.shadow), v(sky.sun), v(sky.moon),
      v(sky.weather), v(sky.controls), layoutInfo};
    pushConstants(0, sizeof(probe), &probe);
    bindResourceView(0, m_atmosphereFaces, nullptr);
    bindResourceView(1, m_atmosphereView.view, nullptr);
    bindResourceSampler(1, repeat);
    bindResourceView(2, drawClouds ? m_atmosphereCloudMap.view : m_atmosphereView.view, nullptr);
    bindResourceSampler(2, repeat);
    bindShader(VK_SHADER_STAGE_COMPUTE_BIT, AtmosphereProbeShader::getShader());
    dispatch(side / 8, side / 8, 6);
    resources.publishPhysicalSky(m_atmosphereProbe, m_physicalSkyFrame);
  }
}
