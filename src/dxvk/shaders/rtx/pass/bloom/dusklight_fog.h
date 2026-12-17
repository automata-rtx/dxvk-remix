#pragma once

#include "rtx/utility/shader_types.h"

#define DUSKLIGHT_FOG_MASK     0
#define DUSKLIGHT_FOG_SCENE    1
#define DUSKLIGHT_FOG_MOTION   2
#define DUSKLIGHT_FOG_PREVIOUS 3
#define DUSKLIGHT_FOG_NEXT     4

struct DusklightFogArgs {
  uint2 inputSize;
  uint2 outputSize;
  float2 jitter;
  uint temporal;
  uint historyValid;
};
