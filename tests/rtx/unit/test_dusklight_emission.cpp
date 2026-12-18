#include "../../../src/dxvk/rtx_render/rtx_dusklight_emission.h"

#include <array>
#include <cstring>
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

// Ground shares the secondary map slot and texture flags with particle masks.
// Exercise their separation without a D3D device or a frame capture.
static void testGroundBlend(dxvk::LegacyMaterialData ground) {
  using namespace dxvk;
  const auto original = ground.getHash();
  Rc<ManagedTexture> layer = new ManagedTexture;
  layer->m_uniqueKey = 789;
  layer->m_assetData = new EmissionTestAsset;
  const_cast<TextureRef&>(ground.getColorTexture2()) = TextureRef(layer);
  ground.textureColorOperation = DxvkRtTextureOperation::SelectArg1;
  const auto ordinary = ground.computeIdentityHash();
  ground.groundBlend = true;
  const auto blended = ground.computeIdentityHash();
  ground.textureColorOperation = DxvkRtTextureOperation::Modulate;
  require(ground.computeIdentityHash() != blended && ground.getHash() == original,
          "Painted ground must refresh the surface without changing replacement identity");
  ground.textureColorOperation = DxvkRtTextureOperation::SelectArg1;
  require(ordinary != blended && ground.getHash() == original,
          "Ground mode must refresh the surface without changing replacement identity");
  const_cast<TextureRef&>(ground.getColorTexture2()) = ground.getColorTexture();
  require(ground.computeIdentityHash() != blended && ground.getHash() == original,
          "Changing the second ground layer reused the previous material");

  OpaqueMaterialData opaque;
  opaque.setAlbedoOpacityTexture(ground.getColorTexture());
  opaque.setSecondaryTexture(TextureRef(layer));
  MaterialData material(opaque);
  const auto plain = material.getHash();
  material.groundBlend = true;
  const auto terrain = material.getHash();
  OpaqueMaterialData swapped;
  swapped.setAlbedoOpacityTexture(TextureRef(layer));
  swapped.setSecondaryTexture(ground.getColorTexture());
  MaterialData reversed(swapped);
  reversed.groundBlend = true;
  require(terrain != reversed.getHash(), "Reversed ground layers shared a material cache entry");
  material.groundBlend = false;
  material.twoColor = true;
  material.particleMaskMode = 3;
  require(terrain != plain && terrain != material.getHash(), "Ground material alias with plain or masked draws");

  RtSurface surface;
  surface.positionBufferIndex = 1;
  surface.associatedGeometryHash = 0;
  surface.clipPlane = Vector4(0.f);
  auto packedFlags = [&]() {
    std::array<unsigned char, kSurfaceGPUSize> bytes {};
    size_t offset = 0;
    surface.writeGPUData(bytes.data(), offset, SIZE_MAX, 0);
    uint32_t flags;
    // Shader Surface.data13.z is the third word of the fourteenth uint4.
    std::memcpy(&flags, bytes.data() + 13 * 16 + 8, sizeof(flags));
    return flags;
  };
  const auto base = packedFlags();
  surface.groundBlend = true;
  require(packedFlags() == (base | (1u << 29)) && (base & (1u << 29)) == 0,
          "Ground marker changed unrelated GPU flags");
  surface.groundBlend = false;
  surface.twoColor = true;
  surface.particleMaskMode = 3;
  require(packedFlags() == (base | (1u << 16) | (3u << 27)), "Particle flags overlapped ground mode");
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
  testGroundBlend(draw);
  require(emissionGain(draw, false) == 0.f, "Unmarked draw emitted");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 5.f)), "Valid gain rejected");
  require(particleEmissionMultiplier(draw) == 1.f, "Solid gain leaked into particle emission");
  draw.twoColor = true;
  require(particleEmissionMultiplier(draw) == 1.f, "Unblended ramp used a particle gain");
  draw.blendMode.enableBlending = true;
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 10.f)) && particleEmissionMultiplier(draw) == 10.f &&
          emissionGain(draw, true) == 0.f, "Torch multiplier must be independent of solid emission");
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 0.f)) && particleEmissionMultiplier(draw) == 1.f,
          "Unmarked ramp inherited a torch multiplier");
  draw.twoColor = false;
  draw.blendMode.enableBlending = false;
  require(SUCCEEDED(markEmission(&draw.d3dMaterial, 5.f)), "Failed to restore solid gain");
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
  {
    LegacyMaterialData pile = draw;
    pile.d3dMaterial.Emissive = {};
    require(SUCCEEDED(markEmission(&pile.d3dMaterial, 2.f, true)) && !emissionGain(pile, false),
            "A missing mask must never light the wood");
    Rc<ManagedTexture> mask = new ManagedTexture;
    mask->m_uniqueKey = 456;
    mask->m_assetData = new EmissionTestAsset;
    const_cast<TextureRef&>(pile.getColorTexture2()) = TextureRef(mask);
    OpaqueMaterialData coals;
    require(applyEmission(pile, coals, false) && coals.getEmissiveColorTexture().getUniqueKey() == 456 &&
            pile.getHash() == replacement, "Masked emission changed the base or used the wrong texture");
    const auto bright = emissionPreserveKey(pile, pile.computeIdentityHash(), false);
    require(SUCCEEDED(markEmission(&pile.d3dMaterial, 1.f, true)) &&
            emissionPreserveKey(pile, pile.computeIdentityHash(), false) != bright,
            "Live ember gain did not refresh a static pile");
    pile.tFactor = 0xff808080;
    require(!emissionGain(pile, false), "Masked emission leaked into a tinted draw");
  }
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
