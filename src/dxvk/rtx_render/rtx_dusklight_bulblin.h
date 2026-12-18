#pragma once

#include "../../util/util_matrix.h"
#include <array>
#include <cstdint>

namespace dxvk {
  struct DrawCallState;
  class DxvkContext;
}

namespace dxvk::dusklight {
  struct BulblinPose {
    uint32_t actorId;
    uint32_t materialSlot; // eye, rd_skin, rd_suso, rd_bow
    std::array<Matrix4, 26> matrices; // world joint * model inverse bind
  };

  // Only the command stream thread accesses this state. A material scope can
  // span several D3D9 draws. Each commit can also submit unrelated geometry
  // (e.g. delayed sky), so only expose the pose for the original draw object.
  struct BulblinScope {
    const DxvkContext* owner = nullptr;
    const DrawCallState* draw = nullptr;
    BulblinPose pose {};
  };
  extern thread_local BulblinScope bulblin;

  inline const BulblinPose* activeBulblinPose(const DrawCallState& input) {
    return bulblin.draw == &input ? &bulblin.pose : nullptr;
  }
}
