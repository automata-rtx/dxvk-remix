# Dusklight reconstruction and rebase guide

Start with the [rendering and Remix integration plan](DusklightPlan.md) for
the new runtime baseline, implementation order and acceptance checks.
This guide describes the recovered fork at the revisions below.

Use the guide for the boundary you are rebuilding. These are source checks.
Build success and visual behaviour still need testing.

- **Game interface** — [overlay protocol, timing and input](DusklightOverlay.md)
- **GX to D3D9** — [per-draw data and HUD](DusklightSideChannels.md) and [geometry and skinning](DusklightGeometry.md)
- **Lighting** — [room and effect lights](DusklightLighting.md) and [sky, celestial lights and fog](DusklightAtmosphere.md)
- **Post-processing** — [tone mapping, exposure and bloom](ToneMappingExposureNotes.md)

## Reconstruction baseline

The clean sources lack the former DX9 backend and game-side Remix hooks.
For clues from older commits and divergent branches, see the
[historical recovery notes](history/README.md).

| Source | Revision | What to check |
| :-- | :-- | :-- |
| [Runtime fork](https://github.com/automata-rtx/dxvk-remix/tree/b9a32e44cb2985ca6011369d16ae6db1a74b3408) | `b9a32e44` | DLL and shader sources on `Fixed-Function-dev` at audit time |
| [Dusklight v2.0.3](https://github.com/TwilitRealm/dusklight/tree/40457c6adb381928e4b5fef6ed459ed291edd5e2) | `40457c6adb` | Game code including PC-specific changes |
| [Aurora](https://github.com/encounter/aurora/tree/3227d76c60e1e782ca576610bce61c9e7744d8be) | `3227d76c60` | Dusklight's `extern/aurora` submodule, including GX and the graphics backend |
| [Borealis](https://github.com/encounter/borealis/tree/4ac5e7052a8c49a122f8d57f626b5c75c5ca6968) | `4ac5e7052a` | Companion modules in `extern/borealis`. GX remains in Aurora. |
| [TP decompilation](https://github.com/zeldaret/tp/tree/def29adbab12886082cd2d543d3cf71a7990894a) | `def29adbab` | Original behaviour before port-specific changes |

Dusklight incorporates TP through Git merges. The TP commit above is the
second parent of [merge 7ba789fdc5](https://github.com/TwilitRealm/dusklight/commit/7ba789fdc56403e70473a89a589f6b60aac64521).
It has the same tree (`7fd0f67b97`) as the TP parent of the earlier merge
`c6fd502d01`. Use the pinned TP source for comparison and check the actual
port in Dusklight before adapting any hook.

The runtime branches diverged. At `b9a32e44` (`Fixed-Function-dev`),
`kRequiredProtocol` in `src/dxvk/imgui/dxvk_imgui.cpp` is 18. At `75f84e99`
(`main`) it is 12. Check the relevant branch before reusing a field.

## Reproducing the comparison

Run these in the runtime checkout. At audit time the common ancestor
with `origin/remix-auto-ver` was `a80811b3`. This fixed comparison point
remains useful if the remote moves. The local `main` already has custom code.

```powershell
git merge-base b9a32e44 origin/remix-auto-ver
git diff --name-status a80811b3 b9a32e44
git diff a80811b3 b9a32e44 -- src/d3d9/d3d9_device.cpp
git diff 75f84e99 b9a32e44 -- src/dxvk/rtx_render/rtx_dusklight_env.h
git submodule status --recursive
python scripts/check_dusklight_invariants.py
```

The diff is the file inventory. The sections below describe dependencies
that can break even when a merge has no conflict. Renderer files are under
`src/dxvk/rtx_render/`, shader files under `src/dxvk/shaders/rtx/`.

## Source links at the pinned revisions

| Trace | Dusklight | TP |
| :-- | :-- | :-- |
| Environment | [setLight](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/d_kankyo.cpp#L2283) | [setLight](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/d_kankyo.cpp#L2242) |
| Palette layout | [stage_palette_info_class](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/include/d/d_stage.h#L145) | [stage_palette_info_class](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/include/d/d_stage.h#L137) |
| Sky visibility | [daVrbox_color_set](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/actor/d_a_vrbox.cpp#L69) | [daVrbox_color_set](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/actor/d_a_vrbox.cpp#L65) |
| Cloud alpha | [TEV colour writes](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/actor/d_a_vrbox2.cpp#L308) | [TEV colour writes](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/actor/d_a_vrbox2.cpp#L304) |
| Mist | [fog target](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/actor/d_a_kytag01.cpp#L94) | [fog target](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/actor/d_a_kytag01.cpp#L94) |
| Pattern 9 | [custom colour request](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/actor/d_a_obj_sekizoa.cpp#L1567) | [custom colour request](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/actor/d_a_obj_sekizoa.cpp#L1564) |
| Bloom | [threshold stages](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/m_Do/m_Do_graphic.cpp#L1571) | [threshold stages](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/m_Do/m_Do_graphic.cpp#L1166) |
| Particle data | [dPa_simpleEcallBack::set](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/d_particle.cpp#L808) | [dPa_simpleEcallBack::set](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/d_particle.cpp#L800) |

## Game-side entry points

| Area | Verified in pinned sources | Missing integration |
| :-- | :-- | :-- |
| Environment | `src/d/d_kankyo.cpp`, `drawKankyo`, `setLight`, `setSunpos`. Both copies compute the celestial Z component with a −48000 factor. | No `dKy_celestial_orbit_z_ratio` helper or Remix publisher. Derive and test the angle convention. |
| Particles | `src/d/d_particle.cpp`, `dPa_simpleEcallBack::set` stores particle data including two alpha values, increments a count and can return success. | No API light submission. Validate which effects emit light and how long their handles live. |
| Items | `src/d/actor/d_a_obj_item.cpp`, `daItem_c::_daItem_draw` can call `daItemBase_c::DrawBase` in `d_a_itembase.cpp`, which calls `mDoExt_modelUpdateDL`. | Candidate pickup source. Trace all resulting draws before assigning a metadata lifetime. |
| GX | Aurora's `lib/gx/command_processor.cpp` decodes commands and batches draws. `lib/gx/pipeline.cpp` renders via WebGPU. | DX9 translation, material classification and ordered metadata writes. |
| UI and mods | Dusklight's `src/dusk/ui/` and `src/dusk/mods/loader/` contain the port's own controls. | No option polling, replay logic or acknowledgement of F1 actions. |

### Shadow suppression

In both games, `src/d/d_drawlist.cpp` shares a draw routine between two
shadow types. A return from the top of `dDlst_shadowControl_c::draw` would
skip both types and their GX state changes. Trace them separately.

| Effect | How to identify it | Isolation test |
| :-- | :-- | :-- |
| Ground discs | `dComIfGd_setSimpleShadow` → `setSimple` → `mSimple`. The simple draw loop uses `GX_TG_MTX2x4` and `GX_TG_TEX0`. | `rtx_dusklight_game.h` defaults `game.blobShadows` off. Test a gate before registration increments `mSimpleNum` with both items and NPCs. |
| Projected actors | `dComIfGd_setShadow` in `src/d/d_com_inf_game.cpp` calls `dComIfGd_setRealShadow`. Trace `setReal`, `imageDraw` and the `real->draw()` loop. | Check texture generation and projection separately. The controller uses `GX_TG_MTX3x4` from position and cycles the texture channel every draw. Preserve channel alignment when skipping a caster. |
| Moving overlays | Follow [cloud and mist packets](DusklightAtmosphere.md#81-mist-and-cloud-packets) and [projected water](DusklightSideChannels.md#water-decoding). | Hold the camera still and log which draw and texture matrix change. A projected coordinate alone does not identify a shadow. |

In `imageDraw`, test one, four and five active casters to exercise both
full and partial texture copies. The PC path uses additive blending and
pairs `GXCreateFrameBuffer` with `GXRestoreFrameBuffer`. TP uses logic OR
and sets the viewport and scissor. Preserve the PC restore path.

No single switch for all scrolling or projected effects has been established.
Compare each suppression test with the original caster still visible to Remix.

## Build and shader dependencies

- `src/dxvk/meson.build` lists the atmosphere, **drawmeta**, grade and
  texrep implementations and headers, emissive, env, game, water, AgX and
  GT7. Check the header-only `rtx_dusklight_catrep.h` through its includes.
  `src/d3d9/meson.build` explicitly lists `d3d9_rtx_matrep.h`.
- `scripts-common/compile_shaders.py` walks the input tree. Inspect the
  new `pass/dusklight/` sources, shared `pass/bloom/bloom_downsample.slangh`,
  custom bloom passes, changes to existing bloom passes, and
  `pass/tonemap/{agx,gt7}.slangh`. Keep the licensed GT7 reference separate.
- Root `meson.build` places the local shader directory before RTXDI's
  volumetrics include root. `algorithm/volume_lighting.slangh` wraps the
  submodule header via an explicit path and macro rename. On an RTXDI
  change from `30431e9f`, verify the included function, macro and search order.
  Compiling without this wrapper would lose the custom fog field.

## Environment and lighting

- **Fog and sky.** `rtx_scene_manager.cpp` calls `applyFogOverride` and
  `prepareSceneData`. Follow their separate guards into
  `rtx_dusklight_atmosphere.{h,cpp}`, `rtx_global_volumetrics.{h,cpp}`
  and `rtx_composite.cpp`. Keep the reset of unused ramp arguments, the
  previous froxel range and legacy colour ownership in sync with
  `pass/volume_args.h`, `utility/froxel.slangh`, `pass/composite/` and
  `pass/dusklight/`. Check actual shader reads for every new host field.
- **API lights.** Trace [light sources and counters](DusklightLighting.md)
before choosing IDs. `rtx_remix_api.cpp` turns a nonzero hash into a handle.
Use `CreateLight` with a stable ID for updates, `DrawLightInstance` each
active frame and `DestroyLight` on retirement. Submission is asynchronous.
In `rtx_light_manager.cpp`, preserve the old buffer
  index on replacement in `addExternalLight`, range-check the previous
  index when building the mapping and retire indices for undrawn external
  lights. Snapshot active handles and lights before clearing the active
  list. The accessor and storage are in `rtx_light_manager.h`. Verify an
  animated light, a skipped frame, a reused handle and a camera cut.
- **Capture.** `rtx_game_capturer.{h,cpp}` consumes the snapshot.
  Sphere and distant capture use a handle override for API lights. Rect,
  disk and cylinder report unimplemented capture. The dome is separate.
  The new-distant-light test must consult `distantLights`. Check the
  first and last frames of an animated export, including interpolation.
- **External geometry.** `rtx_remix_api.cpp` hashes complete vertex
  records for both position and UV hash components, with separate indices,
  descriptor and layout inputs before precombining. Changing other vertex
  bytes can change the hash. `SceneManager::submitExternalDraw` overrides
  the material hash when supplied and checks material replacement per
  submesh before using supplied or default material. This lookup alone
  does not prove mesh substitution.

## Materials and draw state

Use the [allocation table](DusklightSideChannels.md#allocated) before
reconciling branches. Check this chain in order.

1. `src/d3d9/d3d9_rtx_utils.cpp` reads vertex colour intent and texture
   transform flags. The count uses the low three bits. The projected
   flag requires at least three components. `d3d9_rtx.cpp` copies pending metadata and calls the
   material report. `d3d9_device.cpp::BindTexture` handles raster replacements.
2. `rtx_materials.cpp` hashes the material channels and metadata flags.
   `rtx_draw_call_tracker.cpp` packs the transform count with projection
   in bit 8. `rtx_scene_manager.cpp` checks preserve eligibility, explicit
   overrides, replacement and water handling, portals, then opaque fallback
   with HD albedo substitution. Preserve this ordering.
3. `rtx_instance_manager.cpp` handles layer hiding, water animation,
   ramp setup and opaque emissive decisions. Recheck `CheckRtInstanceSize`
   after layout changes. `rtx_materials.h` carries ramp flags in bits
   15–16, emission source in 19–20 and projection in 21–22. Projection
   uses a finite nonzero divisor row for three or four components.
   The packed row and other ramp endpoint share `data15.xyz` and `.w`.
4. Compare `concept/surface/{surface.h,surface_shared.h,surface_interaction.slangh}`
   and `concept/surface_material/opaque_surface_material_interaction.slangh`.
   Check the division guard (`abs(divisor) > 1e-9`), the projected path's
   second normal restriction and `mix(rampLo, rampHi, albedo)`.
   Projected surfaces are excluded in `rtx_opacity_micromap_manager.cpp`.

## Options, overlay and diagnostics

- `rtx_option_manager.{h,cpp}` adds the read export. Check the setter and
  registration pointers in `rtx_remix_api.cpp`, plus edit targets and
  deferred values. `src/util/config/config.cpp` separately sorts and writes
  the Dusklight block. `rtx_options.h` defaults `useNewGuiInputMethod` off.
- `src/dxvk/imgui/dxvk_imgui.{h,cpp}` owns F1, the eight tabs and protocol
  strip. Check the option declarations in `rtx_dusklight_{game,env}.h`.
  `src/dxvk/dxvk_objects.h` and `dxvk_device.cpp` expose renderer modules.
- `rtx_types.cpp` calls `catrep::note`. `rtx_scene_manager.cpp` polls the
  `NoSave` counter. `rtx_dusklight_catrep.h` caps the report at 4096
  textures and latches the first value. Material reporting has its own
  `Shape` size check and XXH3 hash in `src/d3d9/d3d9_rtx_matrep.h`.

## Post-processing

Trace grade and bloom slots in `rtx_context.{h,cpp}`, including motion
blur and the tone mapper between slots. Verify `rtx_bloom.{h,cpp}` with
the [game values and threshold](ToneMappingExposureNotes.md#dusklight-bloom-inputs).

For exposure and operator changes compare `rtx_auto_exposure.{h,cpp}`,
`rtx_tone_mapping.{h,cpp}`, `rtx_local_tone_mapping.{h,cpp}`,
`pass/tonemap/` and `pass/local_tonemap/`. Check history reset on cuts,
deprecated settings and migration from `finalizeWithACES`.
`rtx_tone_mapping.cpp` asserts that `ToneMappingApplyToneMappingArgs`
fits the 128-byte limit in `dxvk_limits.h`. This is an upper bound.
`rtx_agx.h` separately checks four operator values against shader constants.

## Verification limits

The invariant script checks selected source and documentation relationships.
It cannot compile shaders, inspect the missing writer, verify capture files
or certify the rendered game. Run from a checkout where `git ls-files`
succeeds. Preserve the generated `RtxOptions.md` workflow and regenerate
from a matching Windows DLL. The pinned headers and consumers take precedence
over stale generated help.

_[History cleanup](history/README.md) removed or replaced 7 lines from `bb4947d4`._
