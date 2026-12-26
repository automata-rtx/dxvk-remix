# Dusklight character replacements

The x64 integration DLL extends the registered D3D9 device without changing the public Remix API. The general runtime remains independent of game rigs.

- [DusklightBulblinEnabledV1](../src/dxvk/rtx_render/rtx_scene_manager.cpp) reports candidate availability. [DusklightBulblinV1](../src/dxvk/rtx_render/rtx_remix_api.cpp) copies 26 finite row-major 3×4 float transforms onto the device command stream. A null matrix pointer clears the scope. [D3D9 submission](../src/d3d9/d3d9_rtx.cpp) limits pose access to the bracketed source draw.
- The scene manager checks all four keys `0x4455534B52440100` through `0x4455534B52440103` for ready mesh replacements with usable geometry, normals, UVs and skinning. Missing, stale or pending sections leave the ordinary draw path active. Keep all four keys in one compatible mod. The packager validates the bind pose and joint order.
- Submit each visible slot once per actor per frame. Use the shared slot for asset lookup and the actor plus slot for instance tracking. Use identity object placement because the full palette already contains world placement. Unbound replacement materials inherit the original game textures.

Verify two actors moving independently, a disabled or incomplete mod, the eye texture and separate weapons.

## Independent skinned parts

Use the key of the **logical part** as the mesh target. A part can span multiple legacy draws. The replacement may contain several bound mesh prims. Every active mesh in that replacement bucket will be submitted, so leave only the intended part in each bucket. Disable preservation of the original draw. Keep the full source joint ordering even when only a few joints have nonzero weights. The receiver treats indices as direct palette indices. It does not remap by name.

The pose includes world placement. A replacement's composed local transform maps its vertices into the game's Y-up centimeter bind space *before* skinning. A Y-up mesh authored in meters needs a scale of 100 exactly once. Inspect the coordinates and root transform after ingestion to avoid double conversion. Use a uniform scale. Loose USD loading and native grouped scene capture are separate features.

- [Slot discovery](../src/dxvk/rtx_render/rtx_scene_manager.cpp) publishes installed mesh keys with prefix `4455534B4C4B01` (Hero) or `4A33` (J3D shape). `DusklightGroupEnabledV1(0)` is the atomic fast check. A specific key returns candidate availability. Initial loads can take up to 30 frames to appear. Hot reload republishes keys when replacements change.
- [DusklightGroupV1](../src/dxvk/rtx_render/rtx_remix_api.cpp) accepts a registered device, a live 64-bit instance identifier, a shared 64-bit key, a count of 1–256 and finite row-major 3×4 matrices in source order. Pass a null matrix pointer to close each bracket. Keep an actor's pose and gating consistent for every packet of its part in a frame.
- Readiness is checked independently per slot on the command stream. All mesh prims must be ready, indexed and carry normals and UVs plus either a rigid bone or mapped skin streams with 1–4 influences. Keep `rtx.skinnedReplacementsInHostMemory` enabled for [palette validation](../src/dxvk/rtx_render/rtx_dusklight_palette.h). Missing, invalid and uploading parts retain the ordinary path for that frame. A ready part replaces all bracketed draws once per actor per frame. Other slots keep their own readiness decisions.
- Set `DUSKLIGHT_GROUP_TRACE=1` before launching to log the frame, slot, instance, mesh count, joint count, input material hash and UV matrix hash per submission. Check the log for one submission per actor and selected part, no extra meshes, restoration of the original when disabled, and independent animation on two instances. The standalone `test_dusklight_palette` checks packed streams, rigid joints and key namespaces.

[Character replacement guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/CharacterReplacement.md)

### Animated group materials

An unbound grouped mesh inherits the live source material and primary texture
transform. Bind a material on a mesh only when it should use the replacement's
own texture coordinates without this motion. A material replacement keyed to
the input hash can still upgrade the active texture without freezing its animation.
Keep one independent slot per animated material. Hero lids (07, 08) vary the
texture pattern. Iris draws (09, 0A) can have different UV motion on each side.

### Conditional catchlights

Set `rtx.dusklight.irisMaterials` to the original material hashes for ordinary
single-eye surfaces with a centered iris. An empty list or
`rtx.dusklight.eyeCatchlight = 0` disables the effect. The default strength
is 0.52 in scene-linear units. Keep eyelids, emissive eyes, multi-eye atlases
and materials with an existing painted highlight out of this list.

The acceleration manager maps reordered surfaces to independent eye records.
The main G-buffer collects visible hits and transformed UVs. After reconstruction,
[the resolve](../src/dxvk/shaders/rtx/pass/bloom/dusklight_eye.comp.slang)
measures localized brightness over the eye and the darker iris separately.
This is a contrast estimate, so an unrelated bright patch can suppress a dot.
Strong peaks immediately suppress the fallback, with a short hold and gradual
return. Only the strength has history. The dot follows the current UV through
the visible aperture and never contributes to GI, reflections or reconstruction.
The pass precedes fog and tonemapping and skips debug views.

Budget is 32 eligible surfaces and 32,768 visible input pixels per eye. Tiny
eyes fade out and overflow keeps only the original shading. Check both eyes
in shade, under a moving point light, through a blink and during gaze motion.
