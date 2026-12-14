# J3D geometry and fixed-function skinning

This is a source trace for a new DX9 writer against the
[pinned game, TP, Aurora and Remix](DusklightRebase.md#reconstruction-baseline).
The first goal is to reproduce the position and normal of a vertex across
draws. Exporting an editable joint hierarchy needs additional information.

## Follow a vertex through a draw

1. In both games, start at `libs/JSystem/src/J3DGraphBase/J3DShape.cpp`.
   `J3DShape::drawFast` can load matrices before each group. The no-matrix
   branch loads the packet base into slot 0. A single material can cover
   several shapes. Preserve [draw order](DusklightSideChannels.md#draw-metadata-and-ordering).
2. In `J3DShapeMtx.cpp`, `J3DShapeMtxMultiConcatView::load` skips table
   entries equal to `0xffff`. A skipped load leaves the previous slot relevant.
   In the ordinary non-LOD path, `getDrawMtxFlag` chooses an animation or
   weighted matrix table and `getDrawMtxIndex` indexes it. Check the separate
   LOD path using `getWEvlpImportantMtxIndex`.
3. In `J3DGraphAnimator/J3DMtxBuffer.cpp`, `calcWeightEnvelopeMtx` combines
   animated joints and inverse binds using the envelope weights. Dusklight
   converts inverse binds with `to_host`. To recover individual influences,
   keep indices and weights before this combination.
4. Aurora's `lib/gx/shader.cpp` decodes the PNMTXIDX byte by dividing by
   three, falling back to `imm.current_pnmtx` when absent. This selects
   a GX slot. Track the matrix that occupied it at issue time. If a merged
   draw reloads a slot, split the draw or remap each distinct load to its
   own D3D palette entry. Record whether the matrix already includes view.

## Check the receiver before choosing a vertex declaration

**An indexed draw can pass the D3D9 checks and still miss skinning.**
Trace the same draw through these locations in the pinned runtime.

| Location | Check |
| :-- | :-- |
| `src/d3d9/d3d9_rtx.cpp`, `processVertices` and `processSkinning` | Fixed-function `D3DVBF_0WEIGHTS` needs blend indices and indexed blending enabled. It selects one matrix per vertex and can proceed without a weight stream. Modes 1–3 need a weight stream and select 2–4 matrices. A programmable vertex shader bypasses this path. |
| `src/dxvk/rtx_render/rtx_types.cpp`, `finalizeSkinningData` | A valid future triggers an assertion on a defined weight buffer. A single active matrix can then be folded into object transforms and the skinning counts cleared. |
| `rtx_scene_manager.cpp` and `rtx_geometry_utils.cpp` | For a draw still requiring skinning, `dispatchSkinning` logs an error and returns if the weight buffer is absent. Test two distinct indices within one draw. A rigid single-matrix draw can hide this issue. |

Compare a declaration with a valid weight stream against an indices-only
control. Inspect both raster and traced geometry in a debug build. The
adapter advertises `MaxVertexBlendMatrixIndex = 8` in `d3d9_adapter.cpp`.
The staging fallback of 255 and `SkinningArgs::bones[256]` in
`pass/gpu_skinning_binding_indices.h` describe storage.
Verify the accepted index range before choosing a batch size.

## Regression checks

- Move only the camera. Check for a second application of view and compare
  object transforms before and after `finalizeSkinningData`.
- Reuse one slot for two groups, then skip its load. Compare split and
  merged draws. Check both positions and normals through an LOD change.
- Animate a joint shared by rigid and weighted parts. Compare two instances
  of the same model and reload the room. Keep model identity separate from
  instance identity and from a temporary palette index.

The [skeleton and fur experiments](history/Renderer.md#incompatible-experiments)
have different interfaces and limits. Neither supplies a skeleton export
in the pinned runtime.
