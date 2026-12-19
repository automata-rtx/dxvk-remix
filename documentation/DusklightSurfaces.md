# Legacy surface fallback

[SceneManager](../src/dxvk/rtx_render/rtx_scene_manager.cpp) exports `DusklightSurfaceFamilyV1(device, previous, family)` on x64. Aurora saves and restores the draw material. The export rejects unknown IDs and an already reserved negative emissive alpha. It encodes the hint in that channel for the existing material snapshot.

| ID | Family | Perceptual roughness |
| --- | --- | ---: |
| 1 | Dry ground | 0.90 |
| 2 | Bark | 0.85 |
| 3 | Stone | 0.80 |

Metallic is zero for all three. Only original, opaque, single-texture legacy fallback draws qualify. Explicit overrides and replacements resolve first. Include the hint in the material preservation key so that a reused draw can change family without changing its mod lookup or capture identity. Keep the ID order synchronized with Aurora.

See the [surface survey](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/SurfaceSurvey.md) for coverage, exclusions and comparisons.
