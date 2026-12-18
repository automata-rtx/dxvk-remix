#pragma once

#include "rtx_materials.h"

namespace dxvk::dusklight {
  // Private V1 transport. Aurora applies this to a copy of the current
  // material for one draw, then restores the unmodified material.
  constexpr float kEmissionV1 = -0x444303;

  constexpr float kMaskedEmissionV1 = -0x444304;

  inline HRESULT markEmission(D3DMATERIAL9* material, float gain, bool masked = false) {
    if (!material || !std::isfinite(gain) || gain < 0.f || gain > FLOAT16_MAX)
      return D3DERR_INVALIDCALL;
    auto& tag = material->Emissive;
    const float marker = masked ? kMaskedEmissionV1 : kEmissionV1;
    if (tag.a < 0.f && tag.a != marker)
      return D3DERR_INVALIDCALL; // Already marked for another Dusklight feature.
    if (gain > 0.f)
      tag = { gain, 0.f, 0.f, marker };
    else if (tag.a == marker)
      tag = {};
    return S_OK;
  }

  // Called only for generated two-colour materials in the existing additive
  // override. Keep the user intensity (including zero) as the master control.
  inline float particleEmissionMultiplier(const LegacyMaterialData& legacy) {
    const auto& tag = legacy.getLegacyMaterial().Emissive;
    return legacy.twoColor && legacy.blendMode.enableBlending && tag.a == kEmissionV1 &&
           tag.r > 0.f && tag.r <= FLOAT16_MAX ? tag.r : 1.f;
  }

  // Aurora uses a white TFACTOR for plain texture RGB. A missing factor
  // (for example after a texture override) is not equivalent to white.
  inline float emissionGain(const LegacyMaterialData& legacy, bool hasColor0) {
    const auto& tag = legacy.getLegacyMaterial().Emissive;
    const bool masked = tag.a == kMaskedEmissionV1;
    if ((!masked && tag.a != kEmissionV1) || !(tag.r > 0.f && tag.r <= FLOAT16_MAX) ||
        legacy.blendMode.enableBlending || legacy.isTextureFactorBlend ||
        legacy.textureColorOperation != DxvkRtTextureOperation::Modulate ||
        legacy.textureColorArg2Source != RtTextureArgSource::Texture ||
        !legacy.getColorTexture().isValid() || legacy.getColorTexture2().isValid() != masked) {
      return 0.f;
    }
    if (masked) {
      // The RGB helper shares the base UV and sampler. Do not tint the wood,
      // inherit vertex lighting or interpret the helper as a coverage mask.
      return !legacy.alphaTestEnabled && !legacy.twoColor &&
             legacy.textureColorArg1Source == RtTextureArgSource::TFactor &&
             (legacy.tFactor & 0xffffffu) == 0xffffffu ? tag.r : 0.f;
    }
    if (legacy.textureColorArg1Source == RtTextureArgSource::VertexColor0) {
      // An ignored COLOR0 stream would substitute white on the GPU.
      return hasColor0 && !legacy.alphaTestEnabled ? tag.r : 0.f;
    }
    if (legacy.textureColorArg1Source != RtTextureArgSource::TFactor || (legacy.tFactor & 0xffffffu) == 0) {
      return 0.f;
    }
    // Shadow Beast markings use GX_GEQUAL 128 AND GX_LEQUAL 255. Keep
    // coverage on the original alpha path, independent of emission strength.
    if (legacy.alphaTestEnabled &&
        (legacy.alphaTestCompareOp != VK_COMPARE_OP_GREATER_OR_EQUAL || legacy.alphaTestReferenceValue != 128)) {
      return 0.f;
    }
    return tag.r;
  }

  inline XXH64_hash_t emissionPreserveKey(const LegacyMaterialData& legacy, XXH64_hash_t identity, bool hasColor0) {
    const float gain = emissionGain(legacy, hasColor0);
    return gain > 0.f ? XXH3_64bits_withSeed(&gain, sizeof(gain), identity) : identity;
  }

  inline bool applyEmission(const LegacyMaterialData& legacy, OpaqueMaterialData& opaque, bool hasColor0) {
    const float gain = emissionGain(legacy, hasColor0);
    if (gain > 0.f) {
      // The existing opaque shader applies the captured colour operation once.
      opaque.setEnableEmission(true);
      if (legacy.getLegacyMaterial().Emissive.a == kMaskedEmissionV1) {
        opaque.setSecondaryTexture(TextureRef{});
        opaque.setEmissiveColorTexture(legacy.getColorTexture2());
      } else {
        opaque.setEmissiveColorTexture(legacy.getColorTexture());
      }
      opaque.setEmissiveIntensity(gain);
      return true;
    }
    return false;
  }
}
