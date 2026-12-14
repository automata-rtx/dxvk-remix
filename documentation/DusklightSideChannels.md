# Dusklight per-draw data

This is the **receiver contract** for [the pinned runtime](DusklightRebase.md#reconstruction-baseline).
The pinned Aurora has no matching writer. Allocate and initialise every field
explicitly, including zeros for unmarked draws. Ordinary D3D material defaults
can accidentally select features. Keep HUD alpha and alpha testing independent
of these metadata fields.

## Allocated

The first column is parsed by `scripts/check_dusklight_invariants.py`. Paths
below are relative to `src/dxvk/rtx_render/` unless otherwise indicated.

| Channel | Receiver interpretation | Source |
| :-- | :-- | :-- |
| `Specular.r` | At least 0.5 forces vertex colours to be treated as material colour. Otherwise use the global baked-lighting option. | `src/d3d9/d3d9_rtx_utils.cpp`, `setLegacyMaterialState` |
| `Specular.g` | At least 0.5 marks an evaluated colour candidate. | `rtx_dusklight_emissive.h`, `isCandidate` |
| `Specular.b` | At least 0.5 signals authored colour. | `authoredColor` |
| `Specular.a` | At least 0.5 signals a self-lit surface. | `selfLit` |
| `Emissive.r` `Emissive.g` `Emissive.b` | Candidate RGB used for classification and radiance. | `candidateColor`, `radianceFor` |
| `Emissive.a` | **Positive values also qualify a candidate** for compatibility with older writers. The score is logged. | `evidenceScore`, `isCandidate`, `rtx_instance_manager.cpp` |
| `Diffuse.r` `Diffuse.g` `Diffuse.b` | Other ramp endpoint, rounded and clamped to bytes, packed as `0x00RRGGBB`. | `dusklightRamp::otherColor` |
| `Diffuse.a` | At least 0.5 requests a ramp when `rtx.dusklight.rampMaterials` is enabled. | `dusklightRamp::isRamp` |
| `Ambient.r` | At least 0.5 selects TFACTOR as the high endpoint, otherwise the low endpoint. | `dusklightRamp::tFactorIsHigh` |
| `Ambient.g` | One-based external material index, zero for none. | `rtx_dusklight_texrep.cpp`, `indexFromAmbientG` |
| `Ambient.b` | Raster sampler stage for that index. | `handleForRasterStage` |
| `Power` | Water code `tag * 100 + layer * 10 + role`. | `rtx_dusklight_water.h`, `packedWater` |

**Emission requires a second decision.** In `rtx_instance_manager.cpp`, the
opaque path handles world-space UI and the eligible legacy emissive blend
override first. With the Dusklight feature enabled, a candidate still needs
both self-lit and authored flags and either the chroma or luminance threshold
in `accepts`. A positive score alone cannot turn on emission. The pickup bit
changes accepted radiance. The colour source option controls the resulting
appearance. Test the colour stages for `GX_CC_RASC` and `GX_CC_RASA`
separately from the alpha stages. Aurora's `lib/gx/shader_info.cpp` sets
`sampledColorChannels` for `GX_CA_RASA` too. A bare texture pass-through
fails the authored-colour criterion in `rtx_dusklight_emissive.h`.

**Zero-score test.** On the eligible opaque path, set `Specular.gba` to
(1,1,1) and `Emissive.a` to zero. Try red `Emissive.rgb`, then mid-grey.
At the defaults, `max(rgb) - min(rgb) ≥ 0.50` or
`dot(rgb, (0.299, 0.587, 0.114)) ≥ 0.70` accepts red and rejects 0.5 grey.
Clear `Specular.g` as a negative control. A colour ramp or a texture hash
alone cannot establish emission. [Particle lights](DusklightLighting.md#from-particles-to-lights)
have independent controls.

**Keep `Ambient.a` reserved.** It is hashed here. This revision has no
ordered-transparency decoder.

## Fixed-function capture and HUD

In `src/d3d9/d3d9_rtx.cpp`, Remix orders eligible fixed-function stages by
the low three bits of the texture coordinate index. It keeps at most two
textures. Check the first selected stage for operations and transforms,
especially when stage 1 uses a lower coordinate index than stage 0.
`d3d9_rtx_utils.cpp` maps unsupported argument combinations to `None`.
In `opaque_surface_material_blending.slangh` the three modulate operations
share an RGB product but differ for alpha. Check opacity independently.

`isRenderingUI` can trigger RTX injection and rasterise the triggering draw
on the primary target. Check fixed-function orthographic detection with Z
writes off and `rtx.uiTextures` separately. Subsequent draws normally stay
rasterised, subject to `skipDrawCallsPostRTXInjection` and configured
ray-traced targets. Log the first trigger and last world draw. Both games
queue targeting graphics on `List3Dlast` in `src/d/d_attention.cpp` before
the 2D game pass in `src/m_Do/m_Do_graphic.cpp`. Trace the targeting arrow
with and without letterboxing. `REMIXAPI_INSTANCE_CATEGORY_BIT_WORLD_UI`
maps to `WorldUI` in `rtx_remix_api.cpp`. That category cannot request
a raster boundary.

## Draw metadata and ordering

For new Boolean per-draw facts, prefer the existing flags word. The C export
in `rtx_dusklight_drawmeta.{h,cpp}` is separate from the Remix API interface.

```cpp
extern "C" void dusklightSetDrawMeta(const void* meta, uint32_t structSize);
// Current payload in order, two uint32_t words
// { 8, 1 } marks a pickup. { 8, 0 } clears all flags.
```

The argument length controls the copy. Null input or fewer than four bytes
leaves the previous state intact. Otherwise the DLL zeroes the local block,
copies up to its size and restores its local size word. Only bit 0
(`kFlagPickup`) is defined here. Pass the actual byte count in both places.

`DusklightDrawMetaState::peek()` in `src/d3d9/d3d9_rtx.cpp` reads one global
block without clearing it. Serialise writes with actual D3D submission and
send an explicit clear after the marked run. A frame boundary is insufficient.

In both game trees, follow `libs/JSystem/src/J3DGraphAnimator/J3DJoint.cpp`
into `J3DGraphBase/J3DDrawBuffer.cpp`. A shape can join an existing
material packet. In `J3DPacket.cpp`, `J3DMatPacket::draw` loads a material
and iterates shapes. Carry the flag to the actual shape and its matrix
groups. Test two shapes sharing a material with only one marked.

In Aurora, `lib/gx/fifo.cpp` has a worker and `lib/aurora.cpp::end_frame`
drains the FIFO. `lib/gx/command_processor.cpp` can merge adjacent draws in
`draw_prim`. Indexed commands also reach `push_gx_draw` directly.
`lib/gx/pipeline.cpp` currently submits WebGPU draws. Carry metadata in command
order through both paths and prevent merging across changes. In
`lib/dolphin/gx/__gx.h`, `GX_WRITE_AURORA`
writes an 8-bit opcode and a 16-bit subcommand. The unknown-subcommand
case logs an error without skipping an arbitrary payload. Keep encoder
and decoder changes together.

Check the full subcommand range in `include/dolphin/gx/GXAurora.h` and
the decoder, including `GX_AURORA_LOAD_ARRAYBASE` through `0x001f`.
The [reported 0x0053–0x0058 assignments](history/Renderer.md#from-j3d-to-the-d3d9-draw)
are absent from the pin. Check for collisions before adding commands.
Round-trip a marked draw, a clear and an ordinary draw. Verify the byte
offset of the next command as well as the flags received by Remix.

## Texture replacements and raster draws

`rtx_dusklight_texrep.{h,cpp}` checks `1 ≤ g ≤ 2²⁴`, computes
`n = floor(g + 0.5f)` and requires `abs(g - n) ≤ 0.001`. Float addition
can already round up at large values. For example, with round-to-nearest
binary32, 8388609 + 0.5f becomes 8388610 and fails the tolerance.
The external handle for a valid index is `0xD05C000000000000 | index`.
The runtime looks up an opaque external material with usable albedo.
Dusklight's `src/dusk/texture_replacements.cpp` loads a directory into Aurora.
Aurora's `lib/gfx/texture_replacement.cpp` scans DDS and PNG files.
In `lib/gx/texture.cpp` pointer and source replacements can change the texture
before upload, including the TLUT path. To keep original texture hashes, trace
both paths before substitution and register pack assets separately. The
Aurora loader supplies no Remix handles.

For the new writer, set `remixapi_MaterialInfo::hash` to the expected
handle value and supply an opaque material with albedo. `CreateMaterial`
in `rtx_remix_api.cpp` casts the hash to a handle and queues texture work.
A returned handle can precede readiness. Compare the original D3D9 texture
hash with the pack enabled and disabled for the same source and TLUT. Also
change the TLUT while keeping the index data fixed. Check both world and
raster results on delayed creation, pack reload and `DestroyMaterial`.

- **World** — `SceneManager::determineMaterialData` checks replacements and
  water before the fallback opaque conversion and `applyAlbedo`. The latter
  uses the index alone. The preserve path checks `awaitingReplacement`.
  A missing or non-opaque handle can be marked settled. Test registration
  before first use and delayed registration separately.
- **Raster** — `D3D9DeviceEx::BindTexture` consults the material at bind time.
  The stage must be in [0, 15] and round to the current sampler. Resolution
  requires both `texrep.enable` and `texrep.applyToRaster`. Test a change of
  index with the same bound texture. `SetMaterial` marks fixed-function
  vertex data dirty without marking textures dirty. A later material
  change alone may miss the bind.

## Water decoding

The receiver rounds a positive float up to 100000 to the nearest integer.
Other values including NaN decode to zero. The units digit is the role
(0 none, 1 surface, 2 projected, other values none). The tens digit is the
layer (0 unknown, 1 shimmer, 2 waves, 3 shoreline, 4 murk, 5 fountain,
6 additive, 7 indirect, other values unknown). Integer division by 100
gives the tag. The decoder has no separate two-digit tag limit.
For example, 921 decodes to tag 9, waves, surface.

`water.enable` gates surface and projected classification. Check replacement
coercion, shoreline and wave blending in `rtx_scene_manager.cpp` and visibility
in `rtx_instance_manager.cpp`. In both game trees, `dKy_bg_MAxx_proc` in
`src/d/d_kankyo.cpp` sets up projected texture matrices for MA10 and MA02.
Read `JUTNameTab` before batching. The game tests MA codes at byte offset
3. Compare suffix, blend state and texgen for distinct MA06 layers. Use the
[recorded names](history/Renderer.md#from-j3d-to-the-d3d9-draw) as test inputs.
With water enabled, `hideProjectedLayer` defaults on and hides the decoded
projected role. Verify the surface survives. Include the MA11 fog-avoidance
matrix as a negative control for water classification.

### Projected texture coordinates

Aurora's `lib/gx/shader.cpp` interpolates three components for
`GX_TG_MTX3x4` and divides XY by Z in the fragment shader. For a view-position
source, test `D3DTSS_TCI_CAMERASPACEPOSITION` with
`D3DTTFF_COUNT3 | D3DTTFF_PROJECTED`. Trace optional normalisation and the
post-matrix before division. Compare varying divisors across a triangle.

**Check requested and resolved texgen.** The material report in `d3d9_rtx.cpp`
masks `TEXCOORDINDEX` with `0xFFFF0000` for `xform.tci`. The switch in
`d3d9_rtx_utils.cpp` compares the entire value. If the low index is 1,
`D3DTSS_TCI_CAMERASPACEPOSITION | 1` can report camera-space position
while `xform.texgen` resolves to `None`. Compare index 0 and 1 with a
single active stage to isolate this from stage ordering.

Check the [CPU and shader encoding](DusklightRebase.md#materials-and-draw-state)
on the first selected stage. Bit 21 of `textureFlags` (`data13.z`) carries
projection. The [transparency experiment](history/Renderer.md#incompatible-experiments)
assigns that same bit to ordered transparency. Resolve the collision on
both sides before combining the implementations.

## Identity and checks

`LegacyMaterialData::computeIdentityHash` in `rtx_materials.cpp` includes all
four RGBA sets, Power and the draw flags. The size word is excluded.
`rtx_scene_manager.cpp` uses this identity as one condition for preserving
a previous result. The replacement lookup uses `getHash()` separately.

When extending the table, update the receiver, writer and identity inputs
together. The invariant script matches a limited set of C++ spellings,
counts some whole-colour references as all four channels, and scans the
materials file for hash fields. It compares the water formula here with the
DLL's constants. It cannot verify Aurora, field meanings or submission order.

For a round trip, alternate marked and unmarked draws with identical geometry
and texture, including a merged batch boundary. Inspect the legacy material
and flags in `D3D9Rtx::internalPrepareDraw` on the first unmarked draw and
the next frame. `GameCapturer::captureMaterial` exports texture, opacity
and sampler information without this full metadata block.
Repeat with a ramp, an opaque emitter, water and a raster HUD replacement.

_[History cleanup](history/README.md) removed or replaced 14 lines from `bb4947d4`._
