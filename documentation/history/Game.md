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

- **One direction.** `DusklightAtmosphere.md` lines 218, 1983–1988 and
  2186–2195 describe `dusk::remix::captureEnv` supplying the active body's
  angles. See [direction checks](../DusklightAtmosphere.md#ambient-grade-and-celestial-direction).
- **Haze.** `75f84e99` (protocol 12) adds `kasumiInnerAlpha`,
  `kasumiOuterAlpha` and `kumoAlpha` alongside RGB in `rtx_dusklight_env.h`.
  Values are normalised. −1 means absent and zero is valid.
  Only outer alpha drives the optional
  [fixed haze mode](../DusklightAtmosphere.md#2-sky-actors-and-haze).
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
  effects. Use the [separate paths](../DusklightRebase.md#shadow-suppression).
- `DusklightAtmosphere.md` lines 1720–1727 place a guarded call at the
  successful tail of `dPa_simpleEcallBack::set`. Search `effect_lights.cpp`
  if the fork resurfaces. See `35243c3d` for the proposed glow test.
- `485e1952` questions when the bridge could read temporary lights.
  Use [the registry and submission checks](../DusklightLighting.md)
  before interpreting the “spot” count.

_Moving guidance to the live docs removed or replaced 27 lines from `2727daf4`._
