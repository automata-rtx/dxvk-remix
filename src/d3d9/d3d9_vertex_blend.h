#pragma once

#include "../dxvk/rtx_render/rtx_option_layer.h"
#include "../util/util_matrix.h"

namespace dxvk {

  // The fixed-function shader indexes a runtime-sized storage buffer. Keep
  // caps, buffer allocation and uploads on the same startup setting.
  struct D3D9ExtendedVertexBlendData {
    static constexpr uint32_t MatrixCount = 10;
    Matrix4 WorldView[MatrixCount];

    static bool enabled() {
      static const bool value = RtxOptionLayer::getMergedConfig()
        .getOption<bool>("d3d9.extendedVertexBlendPalette", false);
      return value;
    }
  };

}
