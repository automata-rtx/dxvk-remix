#pragma once
#include "rtx/utility/shader_types.h"

// One surface lookup per hit. Only the visible pixels of registered eyes
// append records. An overfull eye falls back to physical highlights alone.
#define DUSK_EYE_CAPACITY 32768u
#define DUSK_EYE_LIMIT 32u
#define DUSK_EYE_STRIDE (16u + DUSK_EYE_CAPACITY * 8u)
#define DUSK_EYE_SAMPLES 0
#define DUSK_EYE_COLOR 1

struct DusklightEyeArgs {
  uint2 inputSize;
  uint2 outputSize;
  float2 jitter;
  uint base;
  float strength;
};
