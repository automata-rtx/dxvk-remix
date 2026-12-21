# Dusklight Twilight receiver

Keep this feature on `codex/remix-dusklight`. The [paired contract](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/integration/Runtime.md#hybrid-device-path) records the wire layout. The [Twilight guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/Twilight.md) records artist inputs and comparisons.

* `DusklightTwilightSkyV1` sets a frame-local mode for the original game sky. Under Sky Tuning, `rtx.dusklight.twilightSkyVisible` scales the matte or primary probe (default 0.45), and `rtx.dusklight.twilightSkyLighting` scales lighting and reflections independently (default 1.0). Both multiply the general sky settings. Empty Twilight lists zero both scales. Missing submissions, ordinary worlds and replacement API skies use general gains. Check the frame boundary and API precedence with `test_sky_transforms_gpu`.

* [D3D9 conversion](../src/d3d9/d3d9_rtx_utils.cpp) exports `DusklightSetVertexColorV1`. The caller saves and restores the material around a draw. Consume the emissive-alpha marker before hashing and set the per-draw baked-lighting flag to false. Keep global vertex settings, ordinary legacy draws and decal and water markers independent.
* The export also signals support for the private DSL1 node following a distant-light extension. [API conversion](../src/dxvk/rtx_render/rtx_remix_api.cpp) consumes it only for retained SceneLightAdd/Update. Preserve the public SDK ABI and keep the two capabilities paired.
* The game can supply up to six room lights. Cones use ordinary shaped sphere records, including the upward spotlight in Zora's Domain. The camera sphere uses the actor path. Neither needs the private node. Retained lights can change shape across rooms.
* [Light packing](../src/dxvk/rtx_render/rtx_lights.cpp) retains the 64-byte GPU stride. Distant records reuse data1.yzw for position and data2.w for inverse radius squared. Flag bit 1 enables falloff. Bits 8 through 23 hold a half-precision visibility distance. Preserve unused zero defaults and bit 0 for shaping.
* [Surface sampling](../src/dxvk/shaders/rtx/concept/light/distant_light.slangh) keeps the cap PDF, optionally redirects each sample toward the authored position and limits shadow travel. Volume samples retain ordinary distant behavior. Rebuild the host and affected shaders together.

Verify ordinary daylight, the inn's two distant and three positional lights, an outdoor positional fill and retirement on omission. Compare raw albedo before evaluating light strength. See [initializer ordering](GeneralRemix.md#d3d9-resource-initialization) if a textured surface becomes black on first use.

## SDK distance fog

The private x64 `DusklightDrawInstanceFogV1(info, ranges, rangeCount)` export accepts a main-camera SDK draw and returns a `remixapi_ErrorCode`. Each [76-byte range](../src/dxvk/rtx_render/rtx_dusklight_fog.h) combines a 32-bit exclusive transform end with a resolved 72-byte GX fog record. Ends must increase from zero through the full transform count, or end at one for an ordinary draw. Mode zero stays disabled. Aurora resolves room state or an explicitly requested environmental default before calling. The runtime copies the records before returning.

Submit one batch per mesh variant, including mixed-room grass. The [surface upload](../src/dxvk/rtx_render/rtx_accel_manager.cpp) applies each range to the contiguous point-instancer slots in original transform order. Keep `rtx.gpuResidentScene` off. The private export rejects that alternate backend because it lacks the GX surface table. Public `DrawInstance`, D3D9 fog state, hashes and the hit shader remain independent of this extension.

Check `test_dusklight_fog_transport` for bounds, disabled runs, room changes and deduplication. See the [fog guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/Fog.md) for scene checks.

## Solid emission

Aurora calls `HRESULT WINAPI DusklightSetEmissionV1(D3DMATERIAL9*, float gain)` on a copy of the current material, binds it for the selected shape and restores the original. Zero gain disables the marker. The [receiver](../src/dxvk/rtx_render/rtx_dusklight_emission.h) requires an explicitly marked single texture with blending off. Accept opaque draws and the Shadow Beast markings' cutout (alpha ≥ 128). Keep the original alpha test and coverage. The [opaque shader](../src/dxvk/shaders/rtx/concept/surface_material/opaque_surface_material_interaction.slangh) applies the captured colour operation once before converting to linear radiance.

* `TFACTOR × TEXTURE` uses live RGB for the Palace switch charge and Sol colour. Black disables emission. White passes texture RGB through unchanged regardless of vertex colour. Removing the texture factor via a texture override disables emission. Only this path permits the alpha cutout.
* `DIFFUSE × TEXTURE` preserves Snowpeak window and Temple skylight vertex colours. Require opaque geometry and a captured COLOR0 buffer. The generated surface skips baked-lighting normalization so dark vertices still mask emission. Ignoring vertex colours globally or for this texture removes the buffer and disables this path.

The [scene manager](../src/dxvk/rtx_render/rtx_scene_manager.cpp) includes gain in the preservation key. Explicit materials, mods and ray portals retain priority. Keep capture and replacement hashes unchanged. This path adds no SDK light and leaves other users of the texture alone.

`DusklightSetMaskedEmissionV1` selects a separate RGB emission map on disabled texture stage 1. It shares the base UV and sampler. Only accept opaque white-factor modulation with both textures present. Keep the original slot 0 replacement key and include the changing gain in material preservation. The game uses this for animated wood embers. An absent map must never promote the base wood texture to an emitter.

Run `test_dusklight_emission` for marker and reuse checks. In game, compare Emissive Radiance and nearby stone at fixed exposure with bloom disabled. The ordinary opaque material can emit without the whole-object `isEmissive` sampling flag. Check the unlit switch, pedestal, Sol shell and explicit replacements separately.

## Opaque ground

[The D3D9 receiver](../src/d3d9/d3d9_rtx.cpp) validates Aurora's stage 1 constant `0x44554701`, fixed-function blend and interleaved 44-byte TEX2 layout. Preserve both UV sets and the diffuse alpha in the cache. Surface flag 29 enables independent gradients for UV1 and a blend from the secondary albedo to the primary as alpha rises. Stage 0 SELECTARG1 keeps the primary texture unchanged. MODULATE with DIFFUSE applies painted RGB to the primary alone. Aurora sends the [terrain colour policy](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/TerrainSurvey.md#opaque-ground-blends) through vertex RGB and this operation. Keep the legacy baked-lighting normalisation disabled for these blends. Switching the setting must update the surface while keeping the primary replacement key. Both paths blend before the usual gamma conversion. The cache checks diffuse RGBA and both UVs. The generated opaque material shares a sampler. Keep layer order in its hash and let explicit material and geometry replacements take priority. Rebuild host and shaders together. See the [Ordon controls](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/TerrainSurvey.md#ordon-controls).

## Two-colour particles

For generated additive ramps only, `DusklightSetEmissionV1` supplies a multiplier on the user's emissive blend intensity. The default multiplier is 1. Supported fire effects request 10, including torches and campfires. Disabling the override or setting intensity to zero still works. For billboard recognition rotate Aurora's ABC CDA to ABC ACD locally and retain the submitted index buffer.

[Draw capture](../src/d3d9/d3d9_rtx.cpp) accepts a fixed-function LERP of diffuse and specular by texture 0 with lighting and specular addition disabled. Require the exact 40-byte interleaved FVF and supported alpha equation. Only the generated legacy material takes this path. Keep explicit replacements ahead of it. Preserve primary texture identity and keep palette values out of geometry hashes.

* Optional disabled stage 1 uses `0x44555001` for RGBA modulation, `0x44555002` for the split batched ramp and `0x44555003` for the register ramp. The last two share an RGBA helper containing direct intensity, mask, indirect alpha and indirect intensity. Sample it as linear data at raw UV, transform primary UV and add `(BA × 255 − 128) × asfloat(TFACTOR)`. Only mode 2 uses the helper's R for the secondary endpoint. Apply the outer mask to colour and alpha. If unavailable, retain the ordinary ramp.
* [Surface evaluation](../src/dxvk/shaders/rtx/concept/surface_material/opaque_surface_material_interaction.slangh) reuses the ramp for the existing additive emission override. Keep vertex normalization off. Triangle hits interpolate COLOR1. Procedural billboards store uniform secondary RGB in the upper 24 flag bits. Keep differing corner colours on triangles. Exclude unsupported opacity micromaps.
* Rebuild shaders and host code together. The [draw cache](../src/dxvk/rtx_render/rtx_draw_call_cache.cpp) separates simultaneous palettes. Stationary ramps refresh vertex data even when the BLAS is reusable. Check ordinary and particle-tagged hits, replacement precedence and the [torch control](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/Effects.md#two-colour-particles).
