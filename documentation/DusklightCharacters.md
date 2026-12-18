# Dusklight character replacements

The x64 integration DLL extends the registered D3D9 device without changing the public Remix API. The general runtime remains independent of game rigs.

- [DusklightBulblinEnabledV1](../src/dxvk/rtx_render/rtx_scene_manager.cpp) reports candidate availability. [DusklightBulblinV1](../src/dxvk/rtx_render/rtx_remix_api.cpp) copies 26 finite row-major 3×4 float transforms onto the device command stream. A null matrix pointer clears the scope. [D3D9 submission](../src/d3d9/d3d9_rtx.cpp) limits pose access to the bracketed source draw.
- The scene manager checks all four keys `0x4455534B52440100` through `0x4455534B52440103` for ready mesh replacements with usable geometry, normals, UVs and skinning. Missing, stale or pending sections leave the ordinary draw path active. Keep all four keys in one compatible mod. The packager validates the bind pose and joint order.
- Submit each visible slot once per actor per frame. Use the shared slot for asset lookup and the actor plus slot for instance tracking. Use identity object placement because the full palette already contains world placement. Unbound replacement materials inherit the original game textures.

Verify two actors moving independently, a disabled or incomplete mod, the eye texture and separate weapons. Loose USD loading and native grouped scene capture are separate milestones.

[Character replacement guide](https://github.com/automata-rtx/Dusklight-RTX/blob/main/docs/rendering/CharacterReplacement.md)
