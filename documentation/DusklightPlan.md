# Dusklight rendering and RTX Remix integration plan

**First milestone for modders** — With original assets, a scene must render correctly by category, survive animation and reloads, and produce repeatable Remix captures. Someone using Remix tools should be able to target a character, its materials or a road without editing the game. Keep production asset work on hold until the [acceptance checks](#acceptance-checks) pass.

**Status · 2026-12-14** — Architecture proposed. Source paths checked. The DX9 backend and game integration still need to be built. No rebuilt scene has passed an in-game test. Start at [step 1](#implementation-order).

[Ownership](#where-to-intervene) · [Identity](#identity-and-animation) · [Draw handling](#draw-handling) · [API](#runtime-interface) · [Milestones](#implementation-order) · [Tests](#acceptance-checks) · [Maintenance](#keeping-this-guide-current)

## Baseline and evidence

| Working reference | Use |
| --- | --- |
| [Dusklight v2.0.3 and pins](DusklightRebase.md#reconstruction-baseline) | Dusklight `40457c6adb`, Aurora `3227d76c60` (GX and rendering), Borealis `4ac5e7052a` (companion modules). Compare TP `def29adbab` with the TP-derived code in Dusklight. Keep the standalone decomp checkout as a reference. |
| [General Remix at d70d39c9](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/documentation/GeneralRemix.md) | Base for the new x64 runtime. Keep general improvements on `codex/remix-general`. Derive game extensions from it in a separate fork branch when needed. Load directly, without the Remix bridge. |
| [Recovered implementation notes](DusklightRebase.md) and [history](history/README.md) | The surrounding checkout documents the older DLL at `b9a32e44` and divergent experiments. Check every field, bit assignment and API against the new receiver. The old protocol, exports and game settings are historical evidence. |

**Reported risks** include widespread geometry hash churn, difficult skeletal replacement, changing facial textures, roads over Hyrule Field and HUD order. Use these as required tests. Source checks below establish mechanisms. Confirm the behaviour of individual draws in the rebuilt renderer.

## Where to intervene

Choose the smallest change that has the necessary information, produces correct output and meets measured cost. For equally reliable and efficient solutions, prefer reusable Aurora translation over changes to TP-derived code. Keep game-specific meaning in Dusklight.

| Owner | Responsibility | When to move the decision |
| --- | --- | --- |
| Aurora | Selectable D3D9 backend, GX state, texture conversion, matrix palettes, draw order and batching | Ask the game for a fact when unrelated effects arrive with identical GX state. |
| Dusklight | Renderer selection, game policy, model and pass identity, environment snapshots and API lifetime | If a fact disappears inside J3D or an effect is expensive to generate, add a narrow hook at its source. |
| TP-derived code in Dusklight | Expose original intent or skip verified redundant work behind a capability check | Prefer one explicit registration check over a large downstream classifier. Preserve simulation, counters, state restoration and the original renderer. |
| General Remix | Reusable D3D9 translation, capture and API fixes | Reproduce with a game-independent test. Keep scene names and game rules out of this branch. |
| Dusklight runtime extension | Missing path-tracing capabilities such as an artist-driven sky | First show which required input or result the standard API cannot represent. |

Trace **producer → J3D shape/group → GX command → Aurora batch → D3D9 draw → Remix classification → capture**. Record where information disappears. Prefer direct intent, then unambiguous state translation. Use texture tags for diagnosis or a documented, scoped exception with a negative control. A shared texture can serve different purposes.

## Identity and animation

### Separate the things that change

| Identity | Expected behaviour | Failure to catch |
| --- | --- | --- |
| Mesh replacement target | A repeatable key per intended replaceable part and topology variant. Camera, pose, visibility of neighbours and allocation order leave it stable. | One mesh produces many keys, or unrelated targets collapse onto one key. |
| Live instance | Two copies can share a mesh and have independent transforms, pose and motion history. Reset history at despawn or a discontinuity. | Swapped poses, trails or stale state after reuse. Runtime handles need no cross-launch stability. |
| Source texture and material | Preserve source image, palette, UV set and material slot. Allow deliberate texture frames and palette changes. Record which key selects the replacement. | One material overwrites another, an eye freezes, or an optional pack changes the base target. |
| Per-frame state | Update pose, texture matrices, scrolling, colour, opacity and lighting independently. | A stable key masks stale output or unnecessary geometry rebuilds. |

**D3D9 source check.** The [default asset rule](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_options.h#L282-L291) uses positions, indices and the geometry descriptor. The [descriptor](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_hashing.cpp#L82-L92) includes index and vertex counts, topology and index type. [Hash generation](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/d3d9/d3d9_rtx_geometry.cpp#L127-L214) also tracks other components, including UVs. Capture and replacement consult the active asset rule. Record effective settings for every run.

- Keep object-space positions, index order and width, topology and part boundaries deterministic. Keep camera and instance transforms separate. Test batching with neighbours culled, reordered and restored. Preserve authored splits across materials and matrix groups until merging proves safe.
- Correlate a source model, shape, group and variant with the actual runtime mesh and material keys. A source ID is useful for diagnosis. It changes lookup only if the receiver consumes it. Never derive persistent keys from pointers, temporary slots or draw sequence.
- On drift, compare component hashes at the first divergent draw. Check both unwanted splits and accidental sharing, especially equal positions with different UVs or materials. Fix unstable inputs before changing global hash rules. Document deliberate LOD or topology variants and any migration for existing mods.

### Skinning and faces

**First prototype** — Submit stable rest vertices with indexed fixed-function blending. Keep the changing palette separate. Preserve original joints, parents, bind transforms, indices and weights before J3D combines envelopes. A blended GX matrix can reproduce the pose while losing the individual influences an editor needs.

1. Follow the [J3D matrix trace](DusklightGeometry.md). Resolve each GX slot at draw time, including skipped `0xffff` loads, slot reuse and LOD. Split or remap conflicting loads. Verify view is applied once and normals follow the pose.
2. Test a weighted draw with two active matrices alongside rigid and indices-only controls. [D3D9](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/d3d9/d3d9_rtx.cpp#L890-L926) can accept zero weights. [Finalisation](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_types.cpp#L331-L360) expects a weight buffer and [dispatch](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_geometry_utils.cpp#L280-L332) checks for one. Check reported palette limits, excess influences and split seams. Never silently drop weights.
3. Measure where skinning runs. The general runtime can process eligible draws of up to 256 vertices on the CPU. Target GPU skinning for substantial animated work. Check stable inputs and actual dispatch independently.
4. Inspect exported parts, joints, bind space, weights and animation across frames. Verify a rigid attachment and a weighted part on two instances. The [capturer records blend data and matrices](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_game_capturer.cpp#L637-L674). If the export lacks a usable hierarchy, investigate the [historical skeleton experiment](history/Renderer.md#incompatible-experiments) before designing a small extension. Correct deformation alone cannot establish editability.

**Face source check.** In [Dusklight](https://github.com/TwilitRealm/dusklight/blob/40457c6adb381928e4b5fef6ed459ed291edd5e2/src/d/actor/d_a_alink.cpp#L2033-L2059) and [TP](https://github.com/zeldaret/tp/blob/def29adbab12886082cd2d543d3cf71a7990894a/src/d/actor/d_a_alink.cpp#L2015-L2045), trace `setEyeMove` and `daAlink_matAnm_c::calc` for texture translation, `setFaceBtp` for texture selection and `setFaceBtk` for texture transforms. Log actual shapes and material slots during gaze, blinks, dialogue and the status screen. Separate eye geometry remains unverified. Preserve independent material animation even if the body is grouped for replacement.

## Draw handling

Use a small set of explicit draw decisions. Record the originating pass, target, reason and fallback. Keep unsupported combinations visible in a bounded report. Preserve native behaviour when a replacement capability is unavailable.

| Draw family | Initial treatment | Required control |
| --- | --- | --- |
| World, characters, foliage | Submit capturable fixed-function geometry. Translate base texture, vertex colour, texgen, cutout, blending and normals. | Compare camera motion, mirrored transforms, alpha edges and two materials sharing a shape. |
| Terrain and roads | Inspect layering before selecting ordinary geometry, terrain baking or decals. | Compare a road edge and bare ground at grazing angles and across a slope. |
| Water, particles, glass and emissives | Keep distinct passes. Preserve projection, scroll, depth, ordering and opacity. Rework unsupported TEV combinations individually. | Compare a projected water draw with a projected shadow. Check particle brightness independently of emitted lights. |
| Fake shadows and baked illumination | Suppress confirmed duplicate contributions only when the traced equivalent is active. | Test [ground discs, real-shadow maps and moving overlays](DusklightRebase.md#shadow-suppression) independently. Preserve casters, copy channels and framebuffer restoration. |
| Sky, cloud, fog, sunlight and local lights | Preserve resolved artist values. Replace one component at a time and gate its original contribution separately. | Compare [environment transitions](DusklightAtmosphere.md), [light lifetime](DusklightLighting.md), exposure and bloom. Check for double lighting or grading. |
| HUD, menus and overlays | Preserve screen-space rasterisation, alpha and draw order. Keep world markers explicit. | Check targeting, letterbox, fades, cutscenes, menus and a frame with no HUD. |

**Texture selection.** The general [fixed-function receiver](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/d3d9/d3d9_rtx.cpp#L1149-L1224) orders eligible stages by texture coordinate index and retains up to two textures. Record source TEV inputs and the actual selected stages. Test reversed coordinate order, shared UVs, scrolling, projection, palette swaps and alpha separately. Catalogue each approximation with a scene that exposes its error.

### Hyrule Field roads

The former solution is unknown. Capture the base and road separately, including topology, blend factors, depth writes, bias, UVs and vertex alpha. Disable one draw at a time in a diagnostic run.

- A single authored surface should keep its own material. For overlapping, mostly horizontal blended ground layers, evaluate the [terrain baker](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_terrain_baker.h#L67-L73) with the correct up axis.
- For a separate geometric overlay, evaluate [static decal handling](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_options.h#L222-L225). Check the [terrain-to-decal fallback](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/d3d9/d3d9_rtx.cpp#L1276-L1291) when baking is off.
- Compare seams, flicker, floating edges, opacity, shadows, cost and whether a modder can still target the intended surface. Test the same texture on unrelated geometry. Select the rule by surface behaviour and record the evidence.

### HUD and ordering

The [general D3D9 receiver](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/d3d9/d3d9_rtx.cpp#L590-L689) can inject RTX at a qualifying UI draw on the primary target and rasterise that draw. Later draws normally rasterise too. Check post-injection skipping and ray-traced target exceptions. The [WORLD_UI category](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_remix_api.cpp#L697) describes a scene instance. It does not request injection.

1. Trace the last required world draw, first trigger and subsequent targets. Include orthographic draws with depth writes disabled, pre-transformed vertices and `rtx.uiTextures`. Check offscreen passes before moving anything.
2. Both games queue targeting via `d_attention.cpp` on `List3Dlast` before the later 2D HUD in `m_Do_graphic.cpp`. An [old report](https://github.com/automata-rtx/dxvk-remix/commit/a2e88fc0) found that tagging the two arrow textures worked. Reproduce it as a control. Aurora reordering remains unconfirmed.
3. Prefer an explicit pass boundary if detection is ambiguous. Reorder only after proving that depth, copies, blending and intervening draws permit it. Verify no world draw disappears and no HUD element enters scene capture, reflections or temporal history.

## Runtime interface

- **One submission owner per feature.** Prefer D3D9 for replaceable geometry. The general [capturer](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_game_capturer.cpp#L450-L526) skips external API draws even with deterministic API hashes. Require equivalent capture and [replacement lookup](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/src/dxvk/rtx_render/rtx_scene_manager.cpp#L898-L928) before changing that route.
- **Use the [standard API](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/public/include/remix/remix_c.h) first.** Resolve capabilities and device creation requirements before creating the device. Check registration and call results. Prototype one reversible light with known position, colour, lifetime and removal. Test absence, incompatible versions, reset and shutdown. Keep original rendering available.
- **Match data lifetime to its use.** Cache model and resource facts at load. Publish one coherent, frame-numbered snapshot of resolved clock, palette, weather, fog and celestial data before its consuming pass. Invalidate stale state on scene or device changes. Resend a full snapshot on reconnect.
- **Preserve [draw metadata order](DusklightSideChannels.md#draw-metadata-and-ordering).** Carry shape and group facts through queued GX commands and both ordinary and indexed draws. Split batches on incompatible state. Bind and clear at actual submission. Test adjacent marked and unmarked shapes sharing one material. Avoid per-draw string configuration, synchronous readbacks and global mutable latches.
- **Extend only for a demonstrated gap.** Document units, coordinate and colour spaces, ownership, validity, size, version, defaults, reset and fallback on both ends. Keep extensions optional. Validate a consumed result. The [old overlay protocol](DusklightOverlay.md#protocol-registry) is distinct from the SDK version.

## Implementation order

| Step | Deliverable and exit condition |
| --- | --- |
| 1. Trace the baseline | Map renderer selection, device ownership, GX state and original game passes. Record reproducible views, performance and the first point each required fact disappears. Resolve the SDK device path before freezing the backend interface. |
| 2. Bring up native DX9 | Keep the existing renderer selectable. Implement device, presentation, reset, buffers, targets, texture upload, transforms, depth, alpha and basic TEV translation. Render a textured world sample with correct camera motion and draw tracing. |
| 3. Test general Remix immediately | Run that sample through the general DLL. Add repeated scenery, a weighted character with live facial state, road layers and HUD as early test cases. Diagnose hash drift and capture failures before widening coverage or optimising batches. |
| 4. Prove direct integration | Exercise the standard API light and its fallback in the same scene. Confirm frame alignment and no duplicate submission. Record the first missing capability. |
| 5. Expand by category | Complete material handling and effect isolation. Add necessary game extensions one at a time, starting with resolved sky colours and time, then celestial and local lights, weather, fog, water and remaining special effects. Repeat affected checks after each change. |
| 6. Establish the modding baseline | Pass the checks below with original assets. Archive captures and the compatibility record. Then use disposable replacement tests before production art. |

## Acceptance checks

Compare the original renderer, native DX9, DX9 with general Remix and, when present, DX9 with the game extension. Use the same save, camera path, clock, weather, resolution and settings. Match composition, intent, alpha and motion while allowing lighting to change. Disable replacement packs and mods for the baseline.

| Test | Evidence required to pass |
| --- | --- |
| Repeated scenery in Ordon and Hyrule Field | Compare stationary, moving camera, culling, room return and two cold launches. Zero unexplained changes per expected mesh variant and zero unintended aliases. Compare captured keys with live lookup. |
| Character close-up and two animated instances | Rigid and weighted parts follow independent poses. Gaze, blinks and expressions survive without mesh churn. Inspect single-frame and animated exports in the modding workflow. Record editable parts and any missing rig data. |
| Roads, foliage, water and shadows | Check Hyrule Field, Faron Woods and a shoreline at multiple angles. Preserve intended layers and cutouts. No duplicate shadows, lost water projection or category leakage. |
| Targeting and transitions | Exercise HUD on/off, menus, letterboxing, cutscenes, fades and target changes. Record the injection draw and surrounding passes. No missing world elements or duplicated UI. |
| Environment and recovery | Compare dawn, noon, dusk, rain, an interior and Twilight. Test camera cuts, scene reload, disabled extensions and device recreation. No stale lights, doubled effects or abrupt unintended palette jumps. |
| Performance | Compare repeated warm runs and cold traversal separately. Record hardware, settings, median and 95th percentile frame time, CPU submission, uploads, skinning, acceleration structure builds/refits, GPU shading, memory and stalls. Set budgets from baseline measurements. Investigate regressions before accepting a new path. |

**Diagnostics** — Save a bounded trace with revisions, effective hash rules, frame, pass, source part, instance, matrix palette, component hashes, selected textures, material key, category, destination and reason. Count unsupported states and retain the first example. Compare traces at the first mismatch. Profile with verbose logging off.

**After the original-asset baseline** — Use isolated, reversible test overrides in Remix tools for one rigid part, one animated character and one road or material. Confirm intended scope, continued animation, reload stability and clean removal without game-format edits. Record any unsupported workflow before promising replacement support.

## Keeping this guide current

Update the status at the top and the relevant row when evidence changes. Keep the detailed trace in the linked specialist guide. Distinguish recollection, source inspection, build, captured result and in-game verification. Replace superseded conclusions and move obsolete detail into [history](history/README.md).

When tracing game intent, search literal spellings and variants such as `kankyo`, `wether` and `weather`. Confirm meaning through callers and writes in both game trees. Check the port for PC-specific differences before placing a hook.

For each decision record **feature · owner and hook · inputs and lifetime · reason · fallback · negative control · measured cost · revisions and evidence · remaining risk**. For each upstream update repeat the [general merge checks](https://github.com/automata-rtx/dxvk-remix/blob/d70d39c9c8fa5e6006af4cf4bfa38e351e0ce3ec/documentation/GeneralRemix.md#upstream-merge-checklist), compare saved identities and captures, and rerun affected scenes before updating pins.
