# General Remix improvements

This guide covers the general-purpose changes on `codex/remix-general`. For an upstream update, start with the [merge checklist](#upstream-merge-checklist). For settings, see [sky tuning](#sky-tuning), [exposure and tone mapping](#exposure-and-tone-mapping) and the [generated option reference](../RtxOptions.md).

The first integration uses Remix API 0.7.1. Use matching public headers and runtime binaries. The bridge, DLSS preset selection, experimental GPU-resident scene and API table follow upstream.

## D3D9 resource initialization

The ordering fix landed in `99b141b6`. Keep it in the common branch when rebasing game integrations. It has no game-specific markers or public API changes.

New textures can receive a zero clear on the initializer context and an upload on the main context. A deferred RTX resize on the first draw can submit the upload before the next device flush. A later clear then erases the texture contents. [D3D9DeviceEx::EmitCsChunk](../src/d3d9/d3d9_device.cpp) submits pending initializer work before dispatching each chunk to the worker. This preserves queue order without waiting for GPU completion.

On cold and warm launches, check the first textured surfaces in the albedo debug view (32) with DLSS and Ray Reconstruction enabled. Exercise a delayed resolution setup and verify the clear precedes the upload in submission order. Check streaming workloads for extra submissions when changing the batching policy.

## Skinning and matrix palettes

Both settings default to `False` in the general runtime. Set them independently in `rtx.conf` and restart for comparisons.

- `rtx.forceGpuSkinning = True` routes all [Remix skinning dispatches](../src/dxvk/rtx_render/rtx_geometry_utils.cpp) through the existing compute shader. Automatic mode can process mapped, CPU-readable draws of up to 256 vertices on the CPU when no input has a pending GPU write. Compare command-thread time against GPU load and frame pacing. This switch preserves source geometry, draw boundaries and capture data. It cannot recover joint information lost before submission.
- `d3d9.extendedVertexBlendPalette = True` opts into [ten hardware matrices](../src/d3d9/d3d9_vertex_blend.h) and reports maximum index 9. The default preserves eight uploads and the historical reported value 8. Only slots 0–7 are usable on that path. Indexed software vertex processing still provides 256 slots. The limit of four matrices per vertex stays unchanged. Applications that batch by device caps can change mesh hashes when they change batch boundaries.

## D3D9 automation

[Per-draw diagnostics](DrawDiagnostics.md) covers the optional test DLL, JSONL format and automated checks. Keep the default build free of tracing. When merging, review the four draw entry points, both preparation paths and the frame boundary together.

## One-sided blended geometry

Remix usually makes blended surfaces two-sided. When a game layers inside and outside faces at the same depth, the wrong side can cover the intended effect. Add verified geometry asset hashes to `rtx.preserveBlendCullingGeometries` in `rtx.conf`. The default set is empty. Use the combined asset hash reported as `hashInfo.meshHash` for the original draw. A texture hash alone cannot identify an untextured inner shell.

For merges, check `DrawCallState::setupCategoriesForGeometry` and `determineInstanceFlags` together. The former sets the original geometry's `forceCullBit`. The latter preserves the application's cull mode and winding. Explicit two-sided draws, global culling disablement and hair-card exceptions still win. Replacement geometry has its own cull policy. Compare the same view with the tag absent and present. Check that only the intended instance loses the Vulkan triangle-facing cull-disable flag and the mesh remains visible from its intended side.

## Static decals by mesh

Use `rtx.decalGeometries` in `rtx.conf` when a blended overlay shares a texture with surfaces that need ordinary shading. Supply the original `hashInfo.meshHash` values as comma-separated hexadecimal numbers. The default set is empty. This is a direct static decal selection and requires no terrain baker changes.

On merge, check `DrawCallState::setupCategoriesForGeometry` after hash finalization and the blend gate in `rtx_instance_manager.cpp`. Preserve earlier decal, terrain and sky choices. Verify a second blended mesh with the same texture and an opaque control. A geometry hash can be reused across instances, so avoid selecting a mesh that also appears without a backing surface.

## Sky tuning

In **Sky Tuning**, set **Sky Brightness** (`rtx.skyBrightness`, default 1) for the visible background. This is also the base brightness for sky lighting. **Sky Lighting Multiplier** (`rtx.sky.lightingMultiplier`, default 1) scales that base for indirect light, sky reflections and sky sampling in volumetric lighting.

For example, brightness 0.5 and multiplier 2 halve the background radiance while retaining the default lighting. A multiplier of 0 removes sky lighting while keeping the background. A multiplier of 1 preserves existing configs. Direct lights keep their own intensities. Use fixed exposure and global tone mapping for comparisons because adaptation and local tone mapping can change the displayed sky as the scene brightens.

## Exposure and tone mapping

The default exposure mode remains Median. Center weighting changes the number of votes a pixel contributes. It leaves the pixel's luminance unchanged. All modes exclude black from the metered population and receive camera cuts on the ordinary and DLSS Neural Rendering paths. With no usable sample, exposure holds its last value unless Trimmed mode has zero adaptation strength, which forces 1×.

| Option | Values | Default |
| --- | --- | --- |
| `rtx.autoExposure.exposureAverageMode` | 0 Mean, 1 Median, 2 Trimmed | 1 |
| `rtx.tonemap.tonemapOperator` | 0 Dynamic curve, 1 Dynamic curve then ACES, 2 Dynamic curve then AgX, 3 GT7 on the exposed scene | 0 |
| `rtx.localtonemap.tonemapOperator` | 0 No final operator, 1 ACES, 2 AgX, 3 GT7 | 1 |
| `rtx.tonemap.agxLook` | 0 None, 1 Golden, 2 Punchy, 3 GT7 Match (Dusklight branch) | 0 |

Trimmed mode covers −12 to +14 EV100. By default it averages the middle 70% of weighted log luminance from the 25th through the 95th percentile, including partial bins. Open **Exposure Readout** to see the metered range, target, adaptation and multiplier. The panel skips samples while a readback is pending. Set `rtx.autoExposure.adaptationStrength` to 0 for 1× exposure in this mode. Mean and Median retain the configurable EV range and speed.

Local exposure fusion and guided upsampling use the same luminance function. Local mode 0 still measures with ACES. Operator look and saturation settings affect the final image. The neural fast and inverse passes retain their original transforms. See [the generated options](../RtxOptions.md) for controls and legacy `finalizeWithACES` migration.

**GT7 Match** is an optional [AgX look](../src/dxvk/rtx_render/rtx_agx.cpp) fitted for local GT7 at 250 nits. Keep the same shared exposure when switching operators. The preset widens and shifts the log window used for exposure fusion and final combine. The final AgX slope, power and saturation restore midtones and colour. The existing shader accepts all these parameters. Other looks retain their original encoding. The match is approximate, especially near clipping, and does not target the global dynamic curve.

For a regression check use local shadows 1.35, highlights 1.8, GT7 saturation boost 1.13, AgX contrast 1 and saturation 1.06. Compare neutral and coloured ramps, shaded foliage, warm sunsets and bright skies. Check shadow detail independently of mean brightness. AgX applies saturation around the luma **before** the look's power transform, so raising saturation in Punchy can darken grays.

## Projected D3D9 textures

For 2D sampling with `D3DTTFF_PROJECTED`, COUNT3 supplies Q from Z and COUNT4 from W. The shader interpolates numerator and Q before division and uses the quotient rule for the local tangent and gradient basis. A near-zero interpolated Q returns zero coordinates. A matrix with an entirely zero divisor row falls back to affine mapping. The path retains Remix's existing two-component vertex UV input and camera-space position and normal generation. It does not add cubemap sampling, new vertex formats or one-dimensional projection. Projected surfaces skip opacity micromap baking.

The packed GPU surface stays at 256 bytes. Texture flags 24–26 encode the divisor's omitted coefficient, with zero reserved for affine mapping. The CPU normalizes all three rows by the largest-magnitude divisor coefficient and stores the three remaining coefficients in `data15.xyz`. The shader reconstructs the unit coefficient and reports an invalid bounds buffer for projected surfaces. Eye data and explicit UV bounds take precedence. Clip planes and the material index in `data15.w` stay intact. Check both `surface_shared.h` and `RtSurface::writeGPUData` before assigning new bits.

## API assets and capture

- The ordinary API mesh path hashes positions and UVs separately. The descriptor includes counts, layout, UVs, enabled bounds, normals, color and active skinning tuples. The index hash covers index order. Padding, addresses and unused bounds do not contribute. Expect asset IDs to change from the old counter-based implementation. Runtime mesh handles still identify allocations. GPU-resident geometry retains its allocation identifiers.
- External submeshes check replacement materials by their own source hash. A missing material restores the draw's initial hash and uses the default material without a replacement lookup. The upstream external mesh capture exclusion remains in place.
- Light history uses upstream stable identities. A previous slot outside the previous buffer is unmapped in both directions. Capture reads valid current slots after light preparation, covering drawn API lights and retained scene lights. The capture key follows the identity through motion within a session.
- The exporter supports sphere and distant lights. Sphere transforms are sampled, but radiance, radius, shaping parameters and distant direction are initialized on first appearance. First and last times cannot represent gaps in visibility. Check multi-frame exports before relying on animated lighting.

## Configuration

Configuration files serialize matching keys in lexical order. In-process x64 clients can resolve the separate C export `uint32_t getRtxOptionValue(const char* key, char* outValue, uint32_t valueSize)`. Pass a null buffer to query the size including NUL. Unknown keys return 0. An undersized buffer is untouched. Retry if the resolved value grew between calls.

## Upstream merge checklist

### Establish the comparison

| Revision | Purpose |
| --- | --- |
| [`99ef3236`](https://github.com/NVIDIAGameWorks/dxvk-remix/commit/99ef3236bbb03c2a0ed37c672a0ddbc077dc1545) | Original NVIDIA base. Includes upstream API light history and DLSS preset controls. |
| [`a132b88d`](https://github.com/automata-rtx/dxvk-remix/commit/a132b88da4cfb9ad81a1a91218118bd01bb34f62) | First integrated snapshot. Run `git diff 99ef3236 a132b88d` to recover the original general changes. |
| [`b9a32e44`](https://github.com/automata-rtx/dxvk-remix/commit/b9a32e44cb2985ca6011369d16ae6db1a74b3408) | Older implementation preserved on `codex/remix-reference-20260822`. Use for historical intent only. Its surface allocations conflict with upstream and its API predates 0.7. |

Before merging, start on the clean integration branch. These PowerShell commands fetch NVIDIA main for comparison, pin the candidate by SHA and list files changed on both sides. They leave the working tree and remote branches alone.

```powershell
$fork = git rev-parse HEAD
git fetch --no-tags --no-recurse-submodules https://github.com/NVIDIAGameWorks/dxvk-remix.git refs/heads/main
if ($LASTEXITCODE) { throw 'Upstream fetch failed' }
$candidate = git rev-parse FETCH_HEAD
$base = git merge-base $fork $candidate
if ($LASTEXITCODE) { throw 'No common ancestor found' }
git log --oneline "$base..$fork"
$localPaths = git diff --name-only $base $fork
git diff --name-only $base $candidate | Where-Object { $_ -in $localPaths }
```

Record all three SHAs before resolving conflicts on a separate branch in the fork. For each overlapping path, compare `git diff $base $fork -- <path>` and `git diff $base $candidate -- <path>`. Review the companion files below even when Git merges them cleanly. If upstream now implements a feature, verify the same behavior and remove only the redundant part. Keep upstream's light lifetime tracking and DLSS preset recreation logic.

### Review each feature

Use `git show <commit>` for the initial patch. Runtime files below live in [rtx_render](../src/dxvk/rtx_render) and shader paths are relative to [shaders/rtx](../src/dxvk/shaders/rtx).

| Feature and original commits | What to check together |
| --- | --- |
| [D3D9 initialization](#d3d9-resource-initialization) | Check automatic and explicit chunk dispatch, `D3D9Initializer::Flush` and independent context flushes in `Resources::onResize`. Revisit when async startup or command submission changes. |
| [Skinning and matrix palettes](#skinning-and-matrix-palettes) | Check `dispatchSkinning` with small and large animated draws. Keep D3D9 adapter caps, vertex blend storage allocation, matrix upload count and the fixed-function shader's indexed buffer in sync. Test slots 8 and 9 in extended mode and compare the default path with an existing capture. |
| Configuration · `50335024` | [Config::serializeCustomConfig](../src/util/config/config.cpp) filters keys before sorting. In [rtx_option_manager.cpp](../src/dxvk/rtx_render/rtx_option_manager.cpp), preserve the resolved-value lock and size-query contract. Check that the built DLL exports `getRtxOptionValue` separately from `remixapi_Interface`. |
| Lights · `3b003727` | [rtx_light_manager.cpp](../src/dxvk/rtx_render/rtx_light_manager.cpp) validates the previous slot against the **previous** count before writing either mapping. [GameCapturer::captureLights](../src/dxvk/rtx_render/rtx_game_capturer.cpp) runs after preparation invalidates undrawn slots. If frame ordering changes, recheck both API pools, the distinction between retained and replacement lights, and the distant-light map used for initialization. |
| API meshes · `9f3d2283` | Compare `validateSurface` and `remixapi_CreateMesh` in [rtx_remix_api.cpp](../src/dxvk/rtx_render/rtx_remix_api.cpp) with [hashRemixSurface](../src/dxvk/rtx_render/rtx_remix_mesh.h) whenever vertex fields or skinning change. Keep attributes that affect buffer reuse in the topology key. In [rtx_scene_manager.cpp](../src/dxvk/rtx_render/rtx_scene_manager.cpp), preserve the source hash for matching while rendering with the replacement. |
| Exposure · `5b19052a`, `ffcc62d5` | Trace both `autoExposure.dispatch` calls in [rtx_context.cpp](../src/dxvk/rtx_render/rtx_context.cpp) through [rtx_auto_exposure.cpp](../src/dxvk/rtx_render/rtx_auto_exposure.cpp) and the two `pass/tonemap/auto_exposure*` shaders. Preserve histogram weight limits, black-bin exclusion, cut resets and the compute-write to host-read barrier. Skip pending readbacks. |
| Tone mapping · `f7394aae` | Review `rtx_tone_mapping.cpp`, `rtx_local_tone_mapping.cpp`, [operators.slangh](../src/dxvk/shaders/rtx/pass/tonemap/operators.slangh) and [localTonemapLuminance](../src/dxvk/shaders/rtx/pass/local_tonemap/local_tonemapping.slangh). Keep explicit operator choices ahead of legacy settings in the same layer. Retain the AgX and GT7 source registrations in [Meson](../src/dxvk/meson.build) and [license notices](../ThirdPartyLicenses.txt). |
| Projection · `2eda49d6` | [d3d9_rtx_utils.cpp](../src/d3d9/d3d9_rtx_utils.cpp) masks count with `0x7` and generation mode with `0xffff0000`. Trace `projectedTextureCount` through draw identity, dirty checks, cached instances and surface packing. Clear it when replacing the transform for terrain or replacement geometry. Apply translation and scroll as offset × Q before division. Check current and previous texture bases and the opacity micromap exclusion. |
| GPU test teardown · `21ee36a6` | Bare-device fixtures bypass D3D9 shutdown. Declare [TestDeviceCleanup](../tests/rtx/unit/test_device_cleanup.h) after the device and before its contexts. Verify the process exits successfully even when the test prints a pass before teardown. |

For **sky tuning**, keep `compositeArgs.skyBrightness` in [rtx_composite.cpp](../src/dxvk/rtx_render/rtx_composite.cpp) at the master value for both the matte and primary probe. Only the ray constants in [rtx_context.cpp](../src/dxvk/rtx_render/rtx_context.cpp) use `RtxSkyCompositor::calculateLightingBrightness()`. Run `test_sky_transforms_gpu` and compare a sky-facing mirror against the background at multipliers 0, 1 and 4 with fixed exposure.

### Check CPU and shader layouts

- **Surfaces.** Compare [the CPU writer](../src/dxvk/rtx_render/rtx_materials.h), [shared flags](../src/dxvk/shaders/rtx/concept/surface/surface_shared.h), [shader reader](../src/dxvk/shaders/rtx/concept/surface/surface.h) and [divisor reconstruction](../src/dxvk/shaders/rtx/concept/surface/texture_projection.slangh) against the [packing rules](#projected-d3d9-textures). The first integration uses bit 15 for screen-space targets, 19–21 for dissolve, 22 for view models and 23 for additive blending. If upstream claims 24–26 or changes `data15`, redesign both sides and update the packing tests together.
- **Push constants.** Compare [tonemapping.h](../src/dxvk/shaders/rtx/pass/tonemap/tonemapping.h) and [local_tonemapping.h](../src/dxvk/shaders/rtx/pass/local_tonemap/local_tonemapping.h) with the compiled SPIR-V member offsets and C++ sizes. The original global and local final passes each use all 128 bytes. Exposure uses 112 bytes and local luminance uses 96. The separate exposure readout buffer uses 32 bytes. Matching total sizes alone can hide field-order changes.

### Verify the result

After resolving dependency pins, update clean submodule checkouts with `git submodule update --init --recursive`. With the repository build tools on PATH, run from the project root in PowerShell. The unit install step stages the DLLs the API tests load.

```powershell
./build_dxvk.ps1 -BuildFlavour release -BuildSubDir _CompUnitTest_x64 -Backend ninja -EnableTracy false -SkipApics $true -InstallTags unit
if ($LASTEXITCODE) { throw 'Build or unit staging failed' }
meson test -C _CompUnitTest_x64 --no-rebuild -j 1
meson test -C _CompUnitTest_x64 --no-rebuild -j 4
```

Check both results. The first integration passed 69 default tests on Windows x64. The [test manifest](../tests/rtx/unit/meson.build) excludes the optional NGX memory suite by default. Allow extra time for cold shader caches.

| Area | Regression checks |
| --- | --- |
| Projection | `test_texture_transform` checks the packed bytes and coexistence with upstream fields. `test_texture_projection` executes the Slang helper on the CPU. On a textured triangle, vary Q across vertices and toggle COUNT3, COUNT4 and affine draws without changing the mesh. Check for stale transforms and distortion. |
| Exposure and tone mapping | Meter a uniform image with center weighting on and off. The measured EV should agree. At the default Trimmed settings expect 70% retained weight. Test black frames, zero strength, cuts on both rendering paths, and each operator in global and local modes. Compare dark details and highlights with upstream at matched settings. |
| API assets and lights | Run `test_remix_mesh`, `test_remix_api_version` and `test_remix_api_scene_lights`. Separately check identical submissions across launches and an unbound submesh after a replaced one. Capture moving sphere and distant lights over several frames. Verify first appearance, removal, omission and recreation against the [exporter limits](#api-assets-and-capture). |
| Configuration | Run `test_rtx_option`, `test_rtx_option_dynamic` and `test_config_layer_api`. After option changes, review the `RtxOptions.md` generated by `test_documentation` in the build directory, copy it to the source root and rerun that test. |
| Shutdown | If a GPU test crashes after its assertions, repeat `test_camera_reprojection_gpu`, `test_memory_allocator_mapping`, `test_shader_manager_sharing` and `test_replacement_graph_submission` together with `-j 4 --repeat 4`. Check exit codes and device-disposal logs. |

After each merge, record the incoming NVIDIA SHA, the resulting fork commit, any features retired or changed, tests run and checks still outstanding. Keep the original comparison above for recovery. A passing suite alone leaves visual parity, exported animation and frame cost unverified.

## Opacity micromap retention

[Camera cut retention](OpacityMicromap.md#camera-cut-retention) is opt-in. During a merge, check the immediate camera cut, delayed scene clear, replacement invalidation, bake input checks and acceleration structure rebuild notification together. Verify first use after returning to the same view with a warm cache. Keep full clears for asset changes.
