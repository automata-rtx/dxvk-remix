# Game and bridge leads

The [pinned game and TP sources](../DusklightRebase.md#reconstruction-baseline)
contain the reference functions. The missing bridge's timing and rendered
results still need measurement. File names in the old guides refer to
`d5a4524d` unless another revision is given.

## Option exchange

`DusklightOverlay.md` lines 44–69 describe `src/dusk/remix_bridge.cpp`
caching changed strings in `push()` and falling back to a local `ConfigVar`
on a failed read. Log missing keys and replay a full snapshot on reconnect.
An unchanged value alone tells you nothing about connection health.

Lines 548–570 and 623–645 report a quarter-degree clock readout, freeze via
`using_time_control_tag` and waiting for neutral input before rebinding.
Treat that quantisation as display precision. Recheck action ordering and
conflict handling in the port. See [input and requests](../DusklightOverlay.md#2-windows-and-input).

## Sky and fog

- **One direction.** `DusklightAtmosphere.md` lines 218, 1983–1988 and 2186–2195
  describe `dusk::remix::captureEnv` supplying the active body's angles,
  including the moon at night. Test [the game vectors](../DusklightAtmosphere.md#ambient-grade-and-celestial-direction)
  against the disc and shadows. For a distant API light try `-toBody` and
  a full angular diameter in degrees. `rtx_remix_api.cpp` halves it and
  `concept/light/distant_light.slangh` samples opposite the light direction.
  `kWorldToDomeLight` already swaps Y and Z for the dome.
- **Haze.** `75f84e99` (protocol 12) adds `kasumiInnerAlpha`,
  `kasumiOuterAlpha` and `kumoAlpha` alongside RGB in `rtx_dusklight_env.h`.
  Values are normalised. −1 means absent and zero is valid. In
  `rtx_dusklight_atmosphere.cpp` the game-alpha switch selects reported
  outer alpha or falls back to the slider, clamped to [0,1]. Mode 1 in
  `dusklight_sky.comp.slang` uses `lerp(inner, outer, saturate(weight))`.
  Protocol 18 lacks those fields and the shader branch. Test the blend
  against the actual sky materials before adopting it.
- **Height cutoff.** Compare `23ec3d35` (`DusklightAtmosphere.md` §14.12) and `rtx_global_volumetrics.cpp`
  with the baseline. The experiment adds nonnegative camera height to fog
  depth and increases planet radius when needed. Test on high terrain with
  a shortening ramp. The old Lake Hylia report at `b9a32e44` §14.11 gave
  [−3000, 70000]. Its midpoint is 33500, the value called an endpoint in
  the tooltip. The original logs are unavailable.

## Shadows and lights

- `DusklightOverlay.md` lines 392–400 place the blob switch at
  `dDlst_shadowControl_c::setSimple`. The report covered dropped items.
  It establishes no suppression rule for projected actors or scrolling
  effects. Use the [separate paths](../DusklightRebase.md#game-side-entry-points).
- `DusklightAtmosphere.md` lines 1720–1727 place a guarded call at the
  successful tail of `dPa_simpleEcallBack::set`. Search `effect_lights.cpp`
  if the fork resurfaces. For a glow test, `35243c3d` suggests RGB in
  [0,1] with `max(rgb) - min(rgb) ≥ 0.50` or Rec.601 luma ≥ 0.70. These match the
  material defaults in `rtx_dusklight_emissive.h`. Particle controls in
  `rtx_dusklight_game.h` are independent. Test spray alongside flame.
- `485e1952` raises a timing question about the spot registry. In both games,
  `d_a_obj_fireWood2.cpp` offers a point light (`mPow = 500`) and a
  `dKy_BossLight_set` path with a different strength scale. Sample around
  `exeKankyo` in `d_kankyo.cpp`, which clears `field_0x0c18[i].field_0x26`
  and replays pending lights from `field_0x0d58`. Check `effLightsVanilla`.
  The old conversion to radiance is unknown.
- For room lights, check the stay-room count, mask and validity before
  reading `dungeonlight`. The ordinary room path caps the count at six and
  can replace positions in the first two slots with the sun and moon.
