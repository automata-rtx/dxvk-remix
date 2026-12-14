# Renderer leads from the old branches

Check the [live receiver contract](../DusklightSideChannels.md) first.
Revision IDs refer to the [runtime fork](README.md). The game and Aurora
symbols below describe missing code unless identified as pinned.

## From J3D to the D3D9 draw

- **FIFO.** `d5a4524d`, `CLAUDE.md` lines 469–494, reports competing uses
  of `0x0053`, later assigned to water. It reserves `0x0054–0x0057` as
  a block and names `GX_AURORA_SET_DUSKLIGHT_DRAW_META` at `0x0058`.
  No individual assignments for the block are established here. Reconcile
  `GXAurora.h`, writer, payload sizes and decoder together. Commit
  `c39b5eab` describes why the export must follow actual submission order.
- **Water and projection.** The same file, lines 130–136, records
  `cc_MA06_nami_v_x`, `cc_MA06_mizugiwa_v_x` and `cc_MA06_NigoriWater_v_x`
  for waves, shore and murk. Compare names from `JUTNameTab` with blend
  and texgen state before J3D loses the distinction. Both pinned games
  test MA codes at byte offset 3 in `dKy_bg_MAxx_proc`. Use MA11 as a
  projection control. `DusklightAtmosphere.md` lines 1262–1267 describe
  `lib/dx9/dx9_tev.cpp` translating camera-space `GX_TG_MTX3x4` to
  `D3DTTFF_COUNT3 | D3DTTFF_PROJECTED`. Verify the divisor in the captured draw.
- **Pack identity.** `32a74fb8` describes keeping original D3D9 texture
  bytes and loading one external material per replacement. Compare hashes
  with packs on and off, including palette changes. The 16 registrations
  per frame in `d5a4524d` were a game budget. Check `kTexRepCreationsPerFrame`
  in the old guide before using that figure.
- **Lava.** `ad5ece37` reports Goron Mines lava with a 32×32 IA8 texture,
  factor `FFFF0000`, ramp `FF0000 → FFFE63` and score zero. Use this to test
  emission without a positive-score gate. Avoid classifying by texture size.
- **Targeting arrow.** `a2e88fc0`, `DusklightAtmosphere.md` §14.11, reports
  that moving the raster boundary to the arrow worked. `WORLD_UI` sets an
  instance category in `rtx_remix_api.cpp`. It cannot request that boundary.
  Recheck draw order with letterboxing before relying on any texture tag.

## Incompatible experiments

**Transparency.** `e684bb50` records `GXSetDrawClass`. Its
`rtx_dusklight_transparency.cpp` decodes `Ambient.a = class + 256 * phase`.
Phase helps identify draws. Keep the channel reserved. The branch uses
`textureFlags` bit 21 for ordered transparency. At `b9a32e44` the same
bit carries projected coordinates. Compare `rtx_materials.h` with
`concept/surface/surface.h` (`data13.z`) before moving either path.

**Character capture.** At `bf917eab`, `rtx_dusklight_skeleton.{h,cpp}`
defines the branch exports for the proposed integration with
`src/dusk/remix_skeleton.cpp` and `GXSetModelIdentity`.

1. `dusklight_DeclareSkeleton` takes a model key, up to 1024 joints, parent
   indices (−1 for root), row-major model-space 3×4 binds and packed NUL-ended
   names. The group mesh hash depends on the model key alone.
2. Compose D3D blend index → GX slot → joint. `dusklight_SetDrawSkeleton`
   latches model and instance keys and up to 16 mappings on the calling
   thread. `0xffff` means unresolved. Call `dusklight_ClearDrawSkeleton`
   after submission. This latch differs from the global draw metadata.

**Fur attachment.** `0d0ea1ff` describes attachment modes. The later
`78ee640c:documentation/DusklightHair.md` still reports unresolved attachment.
It describes `GXSetPosMtxRest`, rigid bind-space compensation, `GXSetSkinning`
with up to four influences and a virtual 256-entry palette keyed by slot
and load generation. These counts describe different data structures.
Neither experiment is in the pinned runtime.

For a new test, trace `J3DMtxBuffer::calcWeightEnvelopeMtx` and `J3DShapeMtx.cpp`
in both games. J3D can preblend weights and skip `0xffff` matrix loads.
Aurora's `lib/gx/shader.cpp` divides the PNMTXIDX byte by three or uses
the current matrix. Reuse a slot across two groups, mix rigid and weighted
parts and change LOD. Check actual D3D limits too. The pinned
`d3d9_adapter.cpp` advertises `MaxVertexBlendMatrixIndex = 8`.
