#pragma once

#include "rtx/utility/shader_types.h"

#define DUSKLIGHT_BLOOM_INPUT  0
#define DUSKLIGHT_BLOOM_OUTPUT 1

struct DusklightBloomExtractArgs {
  uint2 sourceSize;
  uint2 seedSize;
  float threshold;
};

static const uint kBloomReduce = 0;
static const uint kBloomRing = 1;
static const uint kBloomClassicMix = 2;
static const uint kBloomDuskAdd = 3;
static const uint kBloomCompose = 4;

struct DusklightBloomArgs {
  uint2 outputSize;
  float2 radius;
  float gain;
  float weight;
  uint operation;
  uint dusk;
  uint glow;
  uint softBlend;
  uint blendRGBA;
  uint monoRGBA;
};
