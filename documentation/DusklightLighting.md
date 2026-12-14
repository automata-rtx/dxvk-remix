# Dusklight room and effect lights

Use the [pinned revisions](DusklightRebase.md#reconstruction-baseline).
The two game trees have light sources and particle queues. The runtime has
an API and overlay. The code that chose what to submit is missing. The
checks below describe how to rebuild and validate that choice.

## Identify the source before assigning a handle

Start in `src/d/d_kankyo.cpp` in both games. Log the frame, room, source,
slot, position, colour, distance, spot function and activity flag together.

| Source | What survives | What to test |
| :-- | :-- | :-- |
| Room | `dKy_setLight_nowroom_common` reads `getLightVecInfo()` and caps the ordinary count at six. It writes selected fields of `dungeonlight` only for valid stay-room entries. | Enter a room with fewer lights. Discard stale slots. A switch can reduce reference distance to 0.000001 while the slot remains in the mask. Check `dKy_lightswitch_check` and resolved colour. |
| Sun and moon | When `dKy_SunMoon_Light_Check()` passes, the room routine can replace the first two positions or supply two slots without a room list. | Exclude these from authored room counts and compare with the [celestial feed](DusklightAtmosphere.md#ambient-grade-and-celestial-direction). |
| Registered points | `dKy_plight_set` stores a pointer in `pointlight` and `dKy_plight_cut` clears the slot. | Copy values while valid. Reuse a slot with a new actor and check that the old light retires. |
| Temporary lights | `dKy_BossLight_set` can reject duplicates, run out of space as room count rises or replace a distant entry. `exeKankyo` clears `field_0x0c18[i].field_0x26` and replays pending entries from `field_0x0d58`. | Trace registration, reset, room selection and bridge sampling separately. An empty list has several possible causes. |

**Use the firewood actor as a control.** In `src/d/actor/d_a_obj_fireWood2.cpp`,
`mIsPLight` selects a registered point with `mPow = 500`. The other path
passes a strength approaching 1 when lit to `dKy_BossLight_set`. This path
sets `GX_SP_OFF`. `dKy_BossSpotLight_set` can populate the same array with
a cone. The second count in `env.effLightsVanilla` is labelled “spot” in
the option help. Registry membership alone cannot identify a cone or a
common intensity scale.

## Direction and attenuation

- `dKy_lightdir_set` builds `(cos x cos y, sin x, cos x sin y)` from angles
  in degrees before applying the view transform's inverse transpose.
  `dKy_GlobalLight_set` calls Aurora's `GXInitLightDir`, which negates
  the vector. `dKy_setLight_nowroom_actor` negates it directly. Start with
  the pre-view vector for world-space tests. Rotate the camera around a
  fixed lit wall and check the cone axis and sign.
- Compare `dKy_GXInitLightSpot` with Aurora's `lib/dolphin/gx/GXLighting.cpp`.
  Both disable cutoffs outside (0°, 90°]. Their `GX_SP_RING1` constant
  coefficients differ. For `c = cos(cutoff)`, the game uses `-4c/(1-c)²`
  and Aurora uses `+4c/(1-c)²`. Trace the actual draw before judging a
  mismatch. Aurora evaluates the polynomial in `lib/gx/shader.cpp`.
- In `rtx_remix_api.cpp`, sphere shaping converts `coneAngleDegrees` to
  its cosine. In `concept/light/light_shaping.slangh`, a zero focus exponent
  retains the softened cone. For `GX_SP_RING1` and `GX_SP_RING2`, test a
  plain sphere and count that approximation in `roomLightsUnshapeable`.

**Intensity check.** The point-light call to `dKy_GXInitLightDistAttn`
uses `GX_DA_STEEP`, `r = mPow * 0.001` and `b = 0.99999`. For positive
`mPow`, the distance factor `1 / (1 + (1-b)/b * (distance/r)²)` is about
0.091 at `distance = mPow`. This describes one GX falloff. The default of
19 for `roomLightIntensity` and `effectLightDerivedIntensity` is a tuning
value. The old conversion to radiance remains unknown.

## From particles to lights

In `src/d/d_particle.cpp`, sample the successful tail of
`dPa_simpleEcallBack::set` after colour resolution. Keep the effect ID and
each queued position. `executeAfter` can discard the queue, clip an entry,
add local Y or fail to allocate a particle. Compare requests with emitted
positions before choosing a hook. Avoid lighting the shared emitter twice.

For a first test, compare additive world-space flame and spray. On RGB in
[0,1], try `max(rgb) - min(rgb) ≥ 0.50` or
`dot(rgb, (0.299, 0.587, 0.114)) ≥ 0.70`. This uses the colour thresholds from the
[material test](DusklightSideChannels.md#allocated) with the independent
`game.effectLightMinChroma` and `game.effectLightMinLuma` defaults. The
particle colour source and exclusions still need asset checks.

## Submission checks

Follow [API light lifetime](DusklightRebase.md#environment-and-lighting).
Use separate stable IDs for concurrent sources. Check the active handle
snapshot after submission. An API success code alone cannot show visibility.

`rtx_dusklight_game.h` defaults `roomLights` off and `effectLights` on.
Test each alone, then both on the same fire. Use the intended readouts in
`rtx_dusklight_env.h` and `dxvk_imgui.cpp` to locate duplicates and losses.

- Compare `roomLightsFound`, `roomLightsDrawn` and `roomLightsTracked`
  when toggling a switch and leaving a room. Count cones only on submissions.
- Compare `effLightsEmitters` → `effLightsConsidered` → `effLightsCandidates`
  → `effLightsSites` → `effLightsDrawn`. Check `effLightsDerived` for matches
  to game lights and `effLightsOrphans` for unmatched sources. One fire can
  have several emitters, and a room can contain lights with no particles.
