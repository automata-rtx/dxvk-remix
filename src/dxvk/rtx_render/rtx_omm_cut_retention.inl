// Included in namespace dxvk by rtx_opacity_micromap_manager.cpp.
// Supplement the usual UV/index/material/alpha key only for ordinary cutouts.
// A nonzero signature must match at request, every bake chunk and binding.
static XXH64_hash_t cutRetentionSignature(DxvkDevice* device, const RtInstance& instance) {
  const auto& surface = instance.surface;
  const auto& alpha = surface.alphaState;
  if (instance.getMaterialType() != MaterialDataType::Opaque || instance.isAnimated() ||
      alpha.isFullyOpaque || !alpha.isBlendingDisabled || alpha.alphaTestType == AlphaTestType::kAlways ||
      alpha.isDecal || alpha.isParticle || alpha.emissiveBlend || surface.twoColor ||
      surface.texgenMode != TexGenMode::None || surface.projectedTextureCount ||
      instance.getSecondaryOpacityTextureIndex() != kSurfaceMaterialInvalidTextureIndex ||
      !instance.getMaterialHash() || !instance.getTexcoordHash() || !instance.getIndexHash())
    return kEmptyHash;

  const auto* blas = instance.getBlas();
  if (!blas || blas->input.isGeometryOverriden() ||
      blas->input.getGeometryData().topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)
    return kEmptyHash;
  // The bake shader loads two adjacent floats. Require an unconverted float2
  // so the hashed input and the UVs read during baking describe the same data.
  const auto& uv = blas->modifiedGeometryData.texcoordBuffer;
  if (!uv.defined() || uv.vertexFormat() != VK_FORMAT_R32G32_SFLOAT ||
      blas->input.getGeometryData().texcoordBuffer.vertexFormat() != VK_FORMAT_R32G32_SFLOAT)
    return kEmptyHash;

  // Ordinary mesh keys don't hash per-vertex opacity. With blending disabled,
  // calcOpaqueSurfaceMaterialOpacity returns before any RGB-based blending.
  if (surface.textureAlphaArg1Source == RtTextureArgSource::VertexColor0 ||
      surface.textureAlphaArg2Source == RtTextureArgSource::VertexColor0)
    return kEmptyHash;

  const auto& textures = device->getCommon()->getTextureManager().getTextureTable();
  const auto& samplers = device->getCommon()->getSceneManager().getSamplerTable();
  const auto ti = instance.getAlbedoOpacityTextureIndex();
  const auto si = instance.getSamplerIndex();
  if (ti >= textures.size() || si >= samplers.size() || !samplers[si].ptr())
    return kEmptyHash;

  const auto& texture = textures[ti];
  if (!texture.isValid() || texture.getManagedTexture().ptr())
    return kEmptyHash;
  const auto* view = texture.getImageView();
  if (!view || view->info().type != VK_IMAGE_VIEW_TYPE_2D || !texture.getImageHash() ||
      (view->imageInfo().usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT)))
    return kEmptyHash;

  // dispatchBakeOpacityMicromap forces nearest filtering. Key the resolved
  // image/view and sampler properties, never indices in the per-scene tables.
  const auto& sampler = samplers[si]->info();
  struct BakeInputs {
    uint64_t image, view;
    uint32_t width, height;
    VkSamplerAddressMode u, v, w;
    VkClearColorValue border;
    float transparent, opaque;
    uint32_t vertexOps;
  };
  static_assert(sizeof(BakeInputs) == 64);
  const BakeInputs inputs {
    texture.getImageHash(), view->info().hash(),
    view->imageInfo().extent.width, view->imageInfo().extent.height,
    sampler.addressModeU, sampler.addressModeV, sampler.addressModeW, sampler.borderColor,
    RtxOptions::resolveTransparencyThreshold(), RtxOptions::resolveOpaquenessThreshold(),
    uint32_t(OpacityMicromapOptions::Building::enableVertexAndTextureOperations())
  };
  return XXH3_64bits(&inputs, sizeof(inputs));
}
