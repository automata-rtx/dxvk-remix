#pragma once

#include <array>

#include "d3d9_draw_record.h"
#include "d3d9_rtx.h"

namespace dxvk::drawDiagnostics {
  struct SelectedTexture {
    uint32_t stage;
    uint64_t hash;
  };

  struct DrawTrace : DrawDecision {
    std::array<SelectedTexture, caps::TextureStageCount> textures {};
    uint32_t textureCount = 0;
    uint32_t vertexCount = 0;
    const char* pApi = nullptr;
  };

  // Classification and preparation run synchronously on the calling thread.
  extern thread_local DrawTrace current;

  void begin(const D3D9Rtx& device, const Direct3DState9& state, const char* pApi,
             D3DPRIMITIVETYPE primitiveType, uint32_t primitiveCount);
  void record(const D3D9Rtx& device, const Direct3DState9& state, const D3D9Rtx::DrawContext& draw,
              PrepareDrawFlags flags, uint32_t instanceCount, uint32_t stride);
  void endFrame(const D3D9Rtx& device);
  void release(const D3D9Rtx& device);
}
