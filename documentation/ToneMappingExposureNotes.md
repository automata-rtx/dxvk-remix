# Tone mapping, auto exposure and Dusklight bloom

Source review of [the pinned runtime](DusklightRebase.md#reconstruction-baseline).
Shader paths start at `src/dxvk/shaders/rtx/pass/`. Validate the rendered
result in a build that includes both the game publisher and the DLL.

## Auto exposure

- `tonemap/auto_exposure_histogram.comp.slang` bins the original luminance.
  Centre weighting scales the count by `floor(weight * 64 + 0.5)`. Move a small
  bright patch to the edge. Its contribution should shrink without moving
  to a darker bin. `tonemapping.h` defines 256 bins over −12 to +14 EV100.
- `tonemap/auto_exposure.comp.slang` excludes bin 0 from both the population
  and the percentile-trimmed mean of bin EVs. At the default high percentile
  of 0.95, the upper 5% of **non-black metering weight** is trimmed. A large
  sky can still drive exposure. `trimmedFraction` reports the share retained.
  Test a constant field with varying black borders.
- With no usable samples, `sceneEV` starts at `currentEV`. Adaptation strength
  and the soft limiter still affect the target. Check target and current EV
  separately through a fade to black. `rtx_context.cpp` passes history resets
  and camera cuts to auto exposure. The shader also snaps when the enabled
  `cutSnapThresholdEV` is exceeded. Test a cut and a gradual light change.

## Local tone mapping and operator controls

`local_tonemap/luminance.comp.slang` scores three exposures.
`final_combine.comp.slang` uses the same `localTonemapRuler` for its intensity
probe. Check `local_tonemapping.slangh` when changing either path.

| Operator | Response used for local adaptation |
| :-- | :-- |
| ACES or None | ACES with the fitted curve's black clamp suppressed. Test dark steps with legacy ACES disabled. |
| AgX | Keep the response curve and neutralise slope, offset, power and saturation. |
| GT7 | Keep the curve and force saturation boost to 1 for metering. |

The fork adds `rtx.tonemap.gt7SaturationBoost` to `tonemap/gt7.slangh`.
It scales ICtCp chroma with a smooth roll-off from 0.70 to 0.85 normalised
intensity. Bright sky pixels can fall within that range. Check saturated
colours after gamut clipping and compare at the neutral default of 1.
Preserve the [reference and licence](../src/dxvk/shaders/rtx/pass/tonemap/reference/README.md)
when changing the port. Measure operator cost on the target GPU.

## Dusklight bloom inputs

The mapping below is for [the reconstruction baseline](DusklightRebase.md#reconstruction-baseline).
The game-side publisher is missing. Read the final
`mDoGph_gInf_c::getBloom()` state near draw entry. In both trees,
`src/d/d_kankyo.cpp::setLight` blends table entries. Dusklight then calls
`dusk::ApplyBloomOverride()` from `src/dusk/imgui/ImGuiBloomWindow.cpp`.
The port's `game.bloomMode` separately chooses Dusk (`draw2`, default),
Classic or Off in `src/m_Do/m_Do_graphic.cpp`. A bridge must account for
that choice and avoid applying both game and DLL bloom.

| Game field in `bloom_c` | Proposed `rtx.dusklight.env.*` value |
| :-- | :-- |
| `mEnable`, `mPoint` | `bloomEnable`, `bloomThreshold = mPoint / 255.0`. The normal palette logic disables bloom at 255. |
| `mBlureSize`, `mBlureRatio` | `bloomBlurSize`, `bloomBlurRatio` in native byte units |
| `mBlendColor`, `mMode` | Normalised RGB → `bloomTint`, alpha ÷ 255 → `bloomBaseWeight`, mode 1 → `bloomScreenBlend` |
| `mMonoColor` | Normalised RGB → `monoColor`, alpha ÷ 255 → `monoAmount` |

The Senses entry (3) in `src/d/d_kankyo_data.cpp` has zero mono alpha.
Twilight entries 1 and 2 use 0x60. In both trees `d_a_demo00.cpp` can
set `field_0x12fc` and `field_0x1278` to change the end entries and blend.
The ordinary colour ratio is restored before the mono calculation. A
table ID alone is insufficient to reconstruct a frame.

**Threshold.** The first three GX TEV stages in TP and both PC paths
average red and green, average that result with blue and add signed
`-mPoint / 255`, then multiply the original colour by the clamped scalar.
Trace SWAP1 and SWAP3 through Aurora's `lib/dolphin/gx/GXTev.cpp`,
`lib/gx/regs.cpp::bp_tev_reg` and `lib/gx/shader.cpp`.

In `bloom_dusklight_downsample.comp.slang` the initial 13-tap gather
produces C, optionally converted to gamma space. The result before gain
and the optional cap is `C * saturate(0.25R + 0.25G + 0.5B - T)`.
`DxvkBloom::resolveDusklightParams` in `rtx_bloom.cpp` selects the game
value only when `rtx.bloom.dusklight` (default off), `dusklightFollowGame`
(default on) and `env.enable` are true. Then T is the nonnegative game
threshold times `dusklightThresholdScale`. Otherwise the custom path uses
`dusklightThreshold` (default 0.5). The initial dispatch clamps T to ≥ 0.

**Pass order.** `rtx_context.cpp` runs grade, pre-tonemap bloom slot, motion
blur, tone mapping, post-tonemap bloom slot, lens effects and output conversion.
The custom pass selects one slot, post by default with `dusklightDisplaySpace`.
The master bloom switch gates even mono. The in-place mono prepass uses
red by default or BT.709 luminance by option, and can run with zero burn
intensity or a disabled pyramid. Dusk loads its framebuffer texture before
the mono draw. Check the actual sampled image before assuming equivalence.
Dusk blurs levels 2–6 inclusive and uses `game.bloomMultiplier` while
upsampling. The DLL uses one initial gather then `steps - 1` ring passes
(four at default settings) and its own falloff. Equal threshold equations
do not establish pixel parity.

**Reproduction checks.** In `rtx_bloom.cpp` the UV radii are
`y = max(size, 0) * 448 / height / 6400` and `x = y * 1.3571428 / aspect`.
For six steps, five rings share a gain of `16 * max(ratio, 0) / 255`
via its fifth root. Dusk quantises each tap to `s16(255 * gainPerPass / 8)`.
Compare five DLL upsample iterations with four in Dusk. In `bloom_composite.comp.slang` screen blending scales the tinted
bloom by `max(1 - base, 0)` before adding it to `base * baseWeight`.
The custom path uses burn intensity without the stock 0.01 factor.
Destination alpha survives. Test a bright sky behind dark geometry and
compare before and after tone mapping with exposure fixed.

_[History cleanup](history/README.md) removed or replaced 368 lines from `bb4947d4`._
