# Dusklight Twilight receiver

Keep this feature on `codex/remix-dusklight`. The [paired contract](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/integration/Runtime.md#hybrid-device-path) records the wire layout. The [Twilight guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/Twilight.md) records artist inputs and comparisons.

* [D3D9 conversion](../src/d3d9/d3d9_rtx_utils.cpp) exports `DusklightSetVertexColorV1`. The caller saves and restores the material around a draw. Consume the emissive-alpha marker before hashing and set the per-draw baked-lighting flag to false. Keep global vertex settings, ordinary legacy draws and decal and water markers independent.
* The export also signals support for the private DSL1 node following a distant-light extension. [API conversion](../src/dxvk/rtx_render/rtx_remix_api.cpp) consumes it only for retained SceneLightAdd/Update. Preserve the public SDK ABI and keep the two capabilities paired.
* The game can supply up to six room lights. Cones use ordinary shaped sphere records, including the upward spotlight in Zora's Domain. The camera sphere uses the actor path. Neither needs the private node. Retained lights can change shape across rooms.
* [Light packing](../src/dxvk/rtx_render/rtx_lights.cpp) retains the 64-byte GPU stride. Distant records reuse data1.yzw for position and data2.w for inverse radius squared. Flag bit 1 enables falloff. Bits 8 through 23 hold a half-precision visibility distance. Preserve unused zero defaults and bit 0 for shaping.
* [Surface sampling](../src/dxvk/shaders/rtx/concept/light/distant_light.slangh) keeps the cap PDF, optionally redirects each sample toward the authored position and limits shadow travel. Volume samples retain ordinary distant behavior. Rebuild the host and affected shaders together.

Verify ordinary daylight, the inn's two distant and three positional lights, an outdoor positional fill and retirement on omission. Compare raw albedo before evaluating light strength. See [initializer ordering](GeneralRemix.md#d3d9-resource-initialization) if a textured surface becomes black on first use.
