#include "../../../src/dxvk/rtx_render/rtx_dusklight_emission.h"

#include <limits>
#include <stdexcept>

namespace dxvk {
  Logger Logger::s_instance("test_dusklight_emission.log");

  class EmissionTestAsset final : public AssetData {
  public:
    EmissionTestAsset() { m_hash = 0x1234; }
    const void* data(int, int) override { return nullptr; }
    void placement(int, int, int, uint64_t&, size_t&) const override {}
    void evictCache(int, int) override {}
    void releaseSource() override {}
  };
}

static void require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

int main() {
  using namespace dxvk;
  using namespace dxvk::dusklight;
  Rc<ManagedTexture> image = new ManagedTexture;
  image->m_uniqueKey = 123;
  image->m_assetData = new EmissionTestAsset;
  LegacyMaterialData draw;
  const_cast<TextureRef&>(draw.getColorTexture()) = TextureRef(image);
  draw.setHashOverride(draw.getColorTexture().getImageHash());
  draw.blendMode.enableBlending = false;
  draw.textureColorArg1Source = RtTextureArgSource::TFactor;
  draw.textureColorArg2Source = RtTextureArgSource::Texture;
  draw.tFactor = 0xff808080;
  auto key = [&] { return emissionPreserveKey(draw, draw.computeIdentityHash(), false); };
  const auto original = key();
  const auto replacement = draw.getHash();
  require(emissionGain(draw, false) == 0.f, "Unmarked draw emitted");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 5.f)), "Valid gain rejected");
  const auto lit = key();
  require(lit != original && replacement == draw.getHash(), "Preserve and replacement keys must stay independent");
  OpaqueMaterialData opaque;
  applyEmission(draw, opaque, false);
  require(opaque.getEnableEmission() && opaque.getEmissiveIntensity() == 5.f &&
          opaque.getEmissiveColorTexture().getUniqueKey() == image->m_uniqueKey,
          "Texture factor must be applied in the shader only");
  draw.tFactor = 0xff000000;
  require(!emissionGain(draw, false) && key() != lit, "Black switch retained emission");
  draw.tFactor = 0xff808080;
  draw.blendMode.enableBlending = true;
  require(!emissionGain(draw, false), "Blended shell emitted");
  draw.blendMode.enableBlending = false;
  draw.alphaTestEnabled = true;
  draw.alphaTestCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
  draw.alphaTestReferenceValue = 128;
  OpaqueMaterialData markings;
  markings.setUseLegacyAlphaState(true);
  applyEmission(draw, markings, false);
  require(markings.getEnableEmission() && markings.getUseLegacyAlphaState() && key() != lit &&
          draw.getHash() == replacement, "Cutout lost emission, legacy coverage, or material identity");
  draw.textureColorArg1Source = RtTextureArgSource::VertexColor0;
  require(!emissionGain(draw, true), "Vertex cutout emitted");
  draw.textureColorArg1Source = RtTextureArgSource::TFactor;
  draw.alphaTestReferenceValue = 127;
  require(!emissionGain(draw, false), "Wrong cutout threshold emitted");
  draw.alphaTestReferenceValue = 128;
  draw.alphaTestCompareOp = VK_COMPARE_OP_GREATER;
  require(!emissionGain(draw, false), "Wrong cutout comparison emitted");
  draw.alphaTestEnabled = false;
  draw.alphaTestCompareOp = VK_COMPARE_OP_ALWAYS;
  draw.alphaTestReferenceValue = 0;
  draw.isTextureFactorBlend = true;
  require(!emissionGain(draw, false), "Multi-stage modulation emitted");
  draw.isTextureFactorBlend = false;
  draw.textureColorArg1Source = RtTextureArgSource::None;
  require(!emissionGain(draw, false), "Suppressed texture factor became a plain emitter");
  draw.textureColorArg1Source = RtTextureArgSource::TFactor;
  draw.tFactor = 0xffffffff;
  require(emissionGain(draw, false) == 5.f, "White texture factor dropped pure texture emission");
  draw.textureColorArg1Source = RtTextureArgSource::VertexColor0;
  require(!emissionGain(draw, false), "Vertex modulation mistaken for plain texture emission");
  require(key() != emissionPreserveKey(draw, draw.computeIdentityHash(), true), "Missing COLOR0 retained emission");
  draw.tFactor = 0xff000000;
  OpaqueMaterialData window;
  require(applyEmission(draw, window, true) && window.getEmissiveIntensity() == 5.f &&
          window.getEmissiveColorTexture().getUniqueKey() == image->m_uniqueKey &&
          draw.getHash() == replacement, "Stale texture factor masked COLOR0 or changed material identity");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 0.f)) && !emissionGain(draw, true), "Unmarked COLOR0 draw emitted");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 5.f)), "Failed to restore marker");
  draw.tFactor = 0xff808080;
  draw.textureColorArg1Source = RtTextureArgSource::TFactor;
  draw.textureColorOperation = DxvkRtTextureOperation::Add;
  require(!emissionGain(draw, false), "Additive surface emitted");
  draw.textureColorOperation = DxvkRtTextureOperation::Modulate;
  draw.textureColorArg2Source = RtTextureArgSource::None;
  require(!emissionGain(draw, false), "Missing texture argument emitted");
  draw.textureColorArg2Source = RtTextureArgSource::Texture;
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 3.f)) && key() != lit, "Changed gain retained stale material");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 0.f)) && key() == original, "Failed to restore ordinary draw");
  require(FAILED(markEmission(nullptr, 1.f)) && FAILED(markEmission(&draw.d3dMaterial, -1.f)) &&
          FAILED(markEmission(&draw.d3dMaterial, std::numeric_limits<float>::infinity())), "Invalid input accepted");
  draw.d3dMaterial.Emissive.a = LegacyMaterialData::kDusklightWaterV1;
  require(FAILED(markEmission(&draw.d3dMaterial, 2.f)) && draw.isDusklightWater(), "Overwrote another marker");
}
