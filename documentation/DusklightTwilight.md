# Dusklight Twilight receiver

Keep this feature on `codex/remix-dusklight`. The [paired contract](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/integration/Runtime.md#hybrid-device-path) records the wire layout. The [Twilight guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/Twilight.md) records artist inputs and comparisons.

* `DusklightTwilightSkyV1` sets a frame-local mode for the original game sky. Under Sky Tuning, `rtx.dusklight.twilightSkyVisible` scales the matte or primary probe (default 0.45), and `rtx.dusklight.twilightSkyLighting` scales lighting and reflections independently (default 1.0). Both multiply the general sky settings. Empty Twilight lists zero both scales. Missing submissions, ordinary worlds and replacement API skies use general gains. Check the frame boundary and API precedence with `test_sky_transforms_gpu`.

* [D3D9 conversion](../src/d3d9/d3d9_rtx_utils.cpp) exports `DusklightSetVertexColorV1`. The caller saves and restores the material around a draw. Consume the emissive-alpha marker before hashing and set the per-draw baked-lighting flag to false. Keep global vertex settings, ordinary legacy draws and decal and water markers independent.
* The export also signals support for the private DSL1 node following a distant-light extension. [API conversion](../src/dxvk/rtx_render/rtx_remix_api.cpp) consumes it only for retained SceneLightAdd/Update. Preserve the public SDK ABI and keep the two capabilities paired.
* The game can supply up to six room lights. Cones use ordinary shaped sphere records, including the upward spotlight in Zora's Domain. The camera sphere uses the actor path. Neither needs the private node. Retained lights can change shape across rooms.
* [Light packing](../src/dxvk/rtx_render/rtx_lights.cpp) retains the 64-byte GPU stride. Distant records reuse data1.yzw for position and data2.w for inverse radius squared. Flag bit 1 enables falloff. Bits 8 through 23 hold a half-precision visibility distance. Preserve unused zero defaults and bit 0 for shaping.
* [Surface sampling](../src/dxvk/shaders/rtx/concept/light/distant_light.slangh) keeps the cap PDF, optionally redirects each sample toward the authored position and limits shadow travel. Volume samples retain ordinary distant behavior. Rebuild the host and affected shaders together.

Verify ordinary daylight, the inn's two distant and three positional lights, an outdoor positional fill and retirement on omission. Compare raw albedo before evaluating light strength. See [initializer ordering](GeneralRemix.md#d3d9-resource-initialization) if a textured surface becomes black on first use.

## Solid emission

Aurora calls `HRESULT WINAPI DusklightSetEmissionV1(D3DMATERIAL9*, float gain)` on a copy of the current material, binds it for the selected shape and restores the original. Zero gain disables the marker. The [receiver](../src/dxvk/rtx_render/rtx_dusklight_emission.h) requires an explicitly marked single texture with blending off. Accept opaque draws and the Shadow Beast markings' cutout (alpha ≥ 128). Keep the original alpha test and coverage. The [opaque shader](../src/dxvk/shaders/rtx/concept/surface_material/opaque_surface_material_interaction.slangh) applies the captured colour operation once before converting to linear radiance.

* `TFACTOR × TEXTURE` uses live RGB for the Palace switch charge and Sol colour. Black disables emission. White passes texture RGB through unchanged regardless of vertex colour. Removing the texture factor via a texture override disables emission. Only this path permits the alpha cutout.
* `DIFFUSE × TEXTURE` preserves Snowpeak window and Temple skylight vertex colours. Require opaque geometry and a captured COLOR0 buffer. The generated surface skips baked-lighting normalization so dark vertices still mask emission. Ignoring vertex colours globally or for this texture removes the buffer and disables this path.

The [scene manager](../src/dxvk/rtx_render/rtx_scene_manager.cpp) includes gain in the preservation key. Explicit materials, mods and ray portals retain priority. Keep capture and replacement hashes unchanged. This path adds no SDK light and leaves other users of the texture alone.

Run `test_dusklight_emission` for marker and reuse checks. In game, compare Emissive Radiance and nearby stone at fixed exposure with bloom disabled. The ordinary opaque material can emit without the whole-object `isEmissive` sampling flag. Check the unlit switch, pedestal, Sol shell and explicit replacements separately.
