# Dusklight sky, light and fog

Use this guide to reconstruct the environment feed from the
[pinned sources](DusklightRebase.md#reconstruction-baseline). The DLL can
derive a dome and fog from game values. The `rtx.dusklight.env.*` producer
is missing.

Game paths below apply to both Dusklight and TP unless marked PC.
Runtime filenames refer to `src/dxvk/rtx_render/` and shader paths to
`src/dxvk/shaders/rtx/`. Section numbers used by the code and logs are
retained. [Overlay and protocol](DusklightOverlay.md) covers delivery.

## 1. Sample the resolved environment

In `src/d/d_kankyo.cpp`, `dScnKy_env_light_c::drawKankyo` calls
`setSunpos`, `SetBaseLight`, `setLight`, then `dKy_setLight_nowroom`.
Trace these outputs before choosing a snapshot point. Visibility is also
updated during sky drawing (§2). Log the game frame at each write and
compare with the DLL frame that first resolves it (§3).

**Fog and sky share blend weights.** In both Dusklight v2.0.3 and the pinned
TP source, `stage_palette_info_class` holds `fog_col`, `fog_start_z`,
`fog_end_z` and a `vrboxcol_id` that indexes a separate table of sky colours
(`stage_vrboxcol_info_class`). See `include/d/d_stage.h` in both trees.

In `src/d/d_kankyo.cpp`, `dScnKy_env_light_c::setLight()` uses
`dKy_calc_color_set` for fog colour, `float_kankyo_color_ratio_set` for fog
distances and `kankyo_color_ratio_set` for the sky colour channels. They share
`color_ratio` and `g_env_light.pat_ratio` but apply separate adjustments.
Read the resulting fog and sky values separately when rebuilding the bridge.

| Game output or source | Proposed `env.*` fields | Conversion and limits |
| :-- | :-- | :-- |
| `fog_col`, `mFogNear`, `mFogFar` | `fogColor`, `fogStartZ`, `fogEndZ` | Normalised RGB and world-space distances. Preserve negative starts. Establish `fogActive` independently of colour. |
| `vrbox_sky_col`, `vrbox_kasumi_inner_col`, `vrbox_kasumi_outer_col` | `skyColor`, `kasumiInner`, `kasumiOuter` | Normalised RGB. The sky pass converts to linear. Verify signed GX colours against the final material before clamping. |
| `vrbox_kumo_{top,bottom,shadow}_col` | `kumoTop`, `kumoBottom`, `kumoShadow` | RGB declarations exist. No corresponding colour reads found in the runtime. |
| `wether_pat0`, `wether_pat1`, `pat_ratio` | `colpatPrev`, `colpat`, `colpatBlend` | Previous and current pattern and blend fraction. Check actor overrides, especially §8.6. |
| `mMoyaMode`, `mMoyaCount` | `moyaMode`, `moyaCount` | Readouts in `dxvk_imgui.cpp`. No density calculation reads these fields. |
| `daytime`, `setSunpos()`, sky actors | `daytime`, `sunAzimuth`, `sunElevation`, `sunIsDay`, `sunActive`, `sunFade`, `skyHidden` | Clock and angles in degrees. The header defines azimuth 0 at +Z and 90 at +X. Verify axis conversion, visibility and fade against a frozen clock and moving camera. |

### Ambient grade and celestial direction

For `rtx_dusklight_grade.cpp`, try normalised `actor_amb_col` and
`bg_amb_col[0]` RGB after wolf overrides as `actorAmbient` and `bgAmbient`.
The screen-wide grade requires its own switch (off by default) and the feed.
Defaults mix 25% actor with 75% background, normalise by BT.709 luminance
with a near-black bypass, apply limits, then blend at strength 0.65.

`setSunpos` stores `sun_pos` as a world position,
while `moon_pos` is already an offset. Skip stale samples without a camera
or in `F_SP200`. For a disc direction, normalise `sun_pos - eye` or
`moon_pos`. Try `atan2(x,z)` and `atan2(y,hypot(x,z))` in degrees.
`SetBaseLight` uses the separately updated `sun_light_pos` strictly between
67.5° and 292.5° when `dKy_SunMoon_Light_Check()` passes. Compare that
choice with `dKyr_moon_arrival_check` in `d_kankyo_rain.cpp`, which returns
true above 285° or below 67.5°. Check both at 290° and verify visibility.
The missing publisher's fade curve is unknown.

**Direction check.** Publish the active body's angles, including the moon
at night. Keep azimuth in [−180°, 180°]. The sky shader folds the difference
from `phi` once. An equivalent angle such as 350° can give a different
haze weight from −10° near the seam. At `phi = −170°` the shader gives
proximity 1 versus about 0.0123. Compare those inputs with the clock frozen.
The shader reconstructs `(x,z,y)` from the angles and `kWorldToDomeLight`
already swaps Y and Z. Avoid a second swap.

For a separate `remixapi_LightInfoDistantEXT`, test `direction = -toBody`
in world space and supply the **full** `angularDiameterDegrees`.
`rtx_remix_api.cpp` halves it before conversion to radians.
`concept/light/distant_light.slangh` samples toward the opposite of
the light's travel direction. Verify disc alignment and shadow direction
independently of [local light shaping](DusklightLighting.md#direction-and-attenuation).

### Fog modifiers

- `dKy_fog_startendz_set` supplies **weighted target distances**. Read
  the result after blending. `checkNowWolfPowerUp()` can black out the
  fog and call `dKy_WolfPowerup_FogNearFar` afterwards.
- The `*Gather` fields conditionally stage pattern and blend values.
  There is no second colour interpolation just because a gather field is set.
- `now_fogcol_ratio` is smoothed with `cLib_addCalc`. In
  `d_kankyo_rain.cpp`, sun visibility affects `dKy_set_fogcol_ratio`
  and flash code uses `dKy_addcol_fog_set`. The DLL's `fogColor` help
  text conflates these mechanisms.
- In `src/d/actor/d_a_kytag01.cpp` the Sacred Grove / Lost Woods mist
  target is [−2000, 200]. Distance, strength and camera angle determine
  its weight. Strength can rise, fall or be forced to one. It stages a
  0→1 colour transition and sets moya mode 3 with count proportional to
  strength. Do not expect a fixed duration or the full target everywhere.
  `d_a_tag_waterfall.cpp` has a separate fog adjustment behind
  `enable_fog_adjust`, initially false.

## 2. Sky actors and haze

- `src/d/actor/d_a_vrbox.cpp` calls `daVrbox_color_set` during drawing.
  The zero test sums outer haze, sky and cloud-top RGB. It sets
  `hide_vrbox` and can skip the draw. This flag alone cannot identify an
  interior. The `vrbox_sora.bmd` materials receive sky and inner haze.
- `d_a_vrbox2.cpp` uses bottom and shadow RGB with **cloud-top alpha**,
  outer haze RGBA and a conditional sun model. Both trees call
  `dKy_GxFog_set`. Dusklight guards the subsequent material fog loops
  with `#if !TARGET_PC`. Recheck the PC path before copying TP behaviour.
- `d_kankyo_debug.cpp` labels outer haze `kasumiF` and inner `kasumiB`.
  That naming provides no azimuth or blend equation. The original actors
  use alpha, including inner haze alpha. The protocol 18 RGB fields omit it.

**Known incomplete path.** `rtx_dusklight_atmosphere.cpp` populates
`kasumiBlendMode` and `kasumiFrontWeight`. The shared argument header
declares both. `kasumiFrontWeightIsFromGame()` returns false. More importantly,
`pass/dusklight/dusklight_sky.comp.slang` reads neither field and still
uses `lerp(cb.kasumiOuter, cb.kasumiInner, sunProximity)`. Restoring only
the alpha feed would leave both controls ineffective. A render test should
vary the two colours independently and compare opposite azimuths.

**If restoring fixed haze**, compare the [protocol 12 implementation](history/Game.md#sky-and-fog)
at `75f84e99`. Its mode 1 computes `lerp(inner, outer, saturate(weight))`.
With game alpha enabled, `kasumiOuterAlpha >= 0` overrides the slider.
Test absent (−1), inner only (0), outer only (1) and manual override separately.
Keep the current mode as a control. Check both host resolution and shader
reads. The proposed blend still needs comparison with the game's materials.

## 3. Independent activation and frame timing

See `DxvkDusklightAtmosphere` in `rtx_dusklight_atmosphere.{h,cpp}`.
The environment feed, atmosphere, sky and physical-sky switches all default
off. The main conditions are independent of the protocol warning strip.

| Method | Conditions |
| :-- | :-- |
| `active()` | Atmosphere and feed enabled, `env.fogActive`, valid derived fog. The distances must be finite with end greater than start and end positive. |
| `outdoor()` | Atmosphere and feed enabled and `!env.skyHidden`. This is a rendering heuristic. |
| `skyActive()` | Outdoor condition plus `skyEnable`. Fog can operate without a sky and vice versa. |

`resolveIfStale` computes the derived values lazily once per device frame
when requested. A write after first use can miss that frame. Publish
coherent state before the first consumer and reset stale values on a
transition. Avoid per-frame writes to saved `rtx.volumetrics.*` settings.

## 4. Physical sky weight

`resolvePhysicalWeight` returns zero for a disabled physical model,
atmosphere or feed, a hidden sky, current pattern 9, or night. Otherwise
it multiplies the clamped `physicalMaxWeight`, an elevation term and a
weather term. Elevation uses smoothstep between the configured limits or
a threshold when the upper limit is no higher than the lower one.

The weather term interpolates previous and current weights using clamped
`colpatBlend` (default 1). Pattern zero has weight 1. All other patterns
use clamped `physicalWeatherWeight`. The pattern 9 guard precedes this
interpolation. Fog has a separate `skyAmbientWeight` and can pick up this
sky indirectly through a dome reduction.

## 5. Fog

### 5.1 Ramp and density

Aurora's `lib/dolphin/gx/GXPixel.cpp::GXSetFog` and `lib/gx/shader.cpp`
derive fog from fragment depth with optional range correction and mix RGB
while retaining alpha. In `pass/composite/composite.comp.slang`, Remix uses
`length(viewPosition)`. A common linear ramp does not imply equal depth at
the screen edges. Compare the centre and corners with the same geometry.

For valid distances, `resolve` and `sigmaMatchingRampAt` start with

```
a = max((start + end)/2, zHalfMin, 0.001)
p = clamp((a - start)/(end - start), 0, 0.999)
sigmaMatched = -ln(1 - p) / a * max(densityScale, 0)
```

At the full mist target with the default floor 100, p is about 0.955.
The 4.46× ratio to the older half-opacity estimate applies to this
example. Measure the effective endpoints before predicting density.

### 5.2 Volume and composite

| `fogRampMode` | Implementation |
| :-- | :-- |
| 0, handover | The medium covers the near range. The composite adds a distance-based remainder beyond the grid handover. |
| 1, top up (default) | Homogeneous extinction with an optional density limit. The composite adds residual opacity. |
| 2, exact ramp | The local `algorithm/volume_lighting.slangh` supplies a distance-dependent view field. Light visibility still uses sigma. The host floors the remaining distance and sigma, and requests range scale at least one within the grid limits. The composite still tops up. |

For modes 1 and 2, `dusklightTopUpResidual` computes

```
f = saturate((viewDistance - start)/(end - start))
m = 1 - saturate(mean(volumeAttenuation.rgb))
t = saturate((f - m)/max(1 - m, 0.0001))
```

The scalar identity `(1-m)(1-t) = 1-f` requires the denominator floor to
be inactive and m ≤ f. A zero residual cannot undo excessive medium opacity.
Colour agreement also requires matching ambient terms. Negative starts give
the ideal mode-2 field a nonzero residual even at the camera. Grid limits,
the ramp floor, sampling and lit in-scatter affect the actual image.

### 5.3 Ambient colour

`resolve` sanitises the palette and optionally decodes sRGB
(`fogColorSpace` 0, default 1 uses raw RGB). It applies nonnegative
`fogRadianceScale` and exposure correction. With a valid reduction and
active sky, `skyAmbientMode` chooses off, hue only (default), or full
radiance. `skyAmbientWeight` controls the mix. The dome mean is read back
asynchronously, so a value can describe an earlier frame. With
`fogColorDirectional` off the composite uses the resolved ambient.
Turning it on allows a directional dome sample in the far path.

### 5.4 Exposure and replacement precedence

`resolveExposureCorrection` uses 1 when off, outdoors in mode 1 or with
invalid exposure. Otherwise it uses inverse exposure clamped through
[0.0001, 10000] before inversion. Mode 2 is the default.

`rtx_scene_manager.cpp` retains the first eligible non-NONE fog without
a replacement. A translucent replacement can put the camera in a material
medium. `applyFogOverride` skips its legacy write in that case. When it
writes, the linear fog colour is nonnegative and can exceed 1.
`rtx_composite.cpp` skips legacy `rtx.fogColorScale` only when
`fogColorOverridden()` is true. Volume and composite arguments independently
test `active()`. Test material replacement with both paths enabled.

### 5.5 Volume history

`rtx_global_volumetrics.cpp` bypasses the usual remap when Dusklight is
active and calls `applyVolumeArgs`. `fogAnisotropy` defaults to zero.
`mieAnisotropy` belongs to physical sky scattering. The grid range follows
the end distance with smoothing, snap handling and metre bounds converted
through `getMeterToWorldUnitScale()`. Check `previousFroxelMaxDistance`
and `utility/froxel.slangh` across cuts. Grid allocation uses resolution
and slice count. Verify the actual unit scale in the target configuration.

**Horizontal fog cutoff.** Check the shell separately from grid range.
For active outdoor fog, `rtx_global_volumetrics.cpp` takes the greater of
the configured height in world units and `rampEnd`. The planet centre uses
`project` from `src/util/util_vector.h` to remove camera height above the
origin plane. The shell ceiling directly above the camera is therefore a
world height. Log `dot(cameraPosition, sceneUpDirection)`, shell height
and ramp end while climbing and shortening the ramp. If the camera reaches
the ceiling, compare [the camera-height experiment](history/Game.md#sky-and-fog)
before changing density.

## 8. Game interactions

### 8.1 Mist and cloud packets

In `d_kankyo_wether.cpp`, `dKankyo_cloud_Packet::draw` calls
`drawCloudShadow` and `dKankyo_vrkumo_Packet::draw` calls `drawVrkumo`.
The former responds to `mMoyaMode` in `d_kankyo_rain.cpp`. Trace
`cloud_shadow_move` separately from actor shadows. Both game trees queue
`dKyw_Sun_Draw`, `dKyw_Sunlenz_Draw` and two star submissions separately.
`dKyw_wether_draw2` queues vrkumo. Gate each submission independently and
preserve `daVrbox_color_set` even when suppressing sky geometry.

In `d_kankyo_rain.cpp` the vrkumo colour pass blends top toward bottom
with `1 - mDistFalloff = 0.6 * min(length(mPosition.xz) / 15000, 1)^4`.
The weight tops out at 0.6. Layer RGB scales are 1, 0.8 and 0.92. Alpha
comes from `255 * mAlpha` per billboard. Count the conditional pass with
colour writes disabled separately. The vrbox2 cloud model instead uses
`vrbox_kumo_top_col.a`, blended from `kumo_shadow_col.a` in `setLight`.

### 8.2 Fog avoidance

The `fog_avoid_tag` branch under MA11 in `dKy_bg_MAxx_proc` adjusts
a texture effect matrix. That branch does not change the fog ramp.

### 8.3 Object-specific fog

Compare the global and `tevstr_p` calls to `GXSetFog`. In the actor
calculation, types 9 and 10 can bypass endpoint overrides when
`field_0x1210 != 1`. One environment snapshot loses such variation.

### 8.6 Pattern 9

The current-pattern guard is real. Its interpretation as a Palace of
Twilight detector is unverified. `dKy_sense_pat_get` selects a separate
sense pattern. Both trees also contain real colour-pattern requests.
`src/d/actor/d_a_obj_sekizoa.cpp` calls `dKy_custom_colset(0, 9, ...)`
and later `(9, 10, ...)`. `d_a_e_rdb.cpp` uses 9 as an outgoing pattern.
`dKy_custom_colset` stages the second argument as the current pattern when
its guards allow it. Trace actor, stage, current and previous pattern, blend,
visibility and daylight together. `logColpatOnce` alone cannot establish
where a pattern applies or whether it was sampled during a transition.

## 12. Verification status

Source review only. Retest all modes and the ambient grade with a long
outdoor ramp, an interior, the Sacred Grove transition, wolf senses
and a camera cut. Compare the published values, resolved DLL settings and
rendered result separately. For bloom see [the threshold and feed](ToneMappingExposureNotes.md#dusklight-bloom-inputs).

## 13.1 Moon

`prepareSceneData` scales the moon by clamped `sunFade` when
`skyMoonEnable`, night and `sunActive` agree. The sky shader adds a disc
using the supplied angles. Inspect game billboards and any separately
submitted distant light for duplication. The pinned game supplies no such
Remix light.

## 14. Sky and capture checks

**14.8 Sky fog.** `applyFog` skipping primary misses does not by itself
protect the sky. Check `applySkyContribution`, volume attenuation and
`skyFogMode` (default 1, exempt) together. The generated dome is separate
from the five analytic light types in `concept/light/light_types.h`.

**14.9 Classification.** `rtx_types.cpp` supports `rtx.skyBoxTextures`
and `rtx.skyBoxGeometries`. API instances can carry
`REMIXAPI_INSTANCE_CATEGORY_BIT_SKY` in `rtx_remix_api.cpp`. Geometry
classification requires a usable stable hash. No current DX9 capture
establishes a hash for a particular sky draw.

**14.10 Probe and dome.** Check `rtx_sky.h` and `rtx.skyForceHDR` before
assuming an 8-bit probe. The generated dome path warns when auto detection
is also enabled. Test both sources separately. In `prepareSceneData`, the
physical LUT rebuild depends on positive physical weight and changes in
sky colour or palette influence.

**14.11 Fog ranges.** Record fresh start and end distances in Hyrule Field
and Lake Hylia. Check negative starts. Treat the `fogRampMode` tooltip's
open-world endpoint as unverified.

_[History cleanup](history/README.md) removed or replaced 24 lines from `bb4947d4`._
