#pragma once

#include <cstdint>
#include <vector>

#include "../../util/util_matrix.h"

namespace dxvk {
  struct DrawCallState;
  class DxvkContext;
}

namespace dxvk::dusklight {
  struct GroupPose {
    std::vector<Matrix4> matrices;
    uint64_t instanceId = 0;
    uint64_t slot = 0;
  };

  // A single GX packet can produce several draw calls. Only match the original
  // draw on the CS thread, since it can flush unrelated geometry during commit.
  struct GroupScope {
    GroupPose pose;
    const DxvkContext* owner = nullptr;
    const DrawCallState* draw = nullptr;
  };
  extern thread_local GroupScope group;

  inline const GroupPose* activeGroupPose(const DrawCallState& input) {
    return group.draw == &input ? &group.pose : nullptr;
  }
}
