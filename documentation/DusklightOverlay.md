# Dusklight overlay and game interface

**The runtime implements the window and the option interface.** Neither
the [pinned game nor Aurora](DusklightRebase.md#reconstruction-baseline)
implements the other end. Treat UI descriptions of reconnects, automatic
mod disabling and input capture as intended behaviour. The old
`src/dusk/remix_bridge.cpp` and its verification ledger are unavailable.
The paths below refer to the DLL unless a game or Aurora path is named.

## Protocol registry

`ImGUI::showDusklightStatusStrip` in `src/dxvk/imgui/dxvk_imgui.cpp` checks
`env.enable` first, then compares `env.protocol` to `kRequiredProtocol` in
both directions. On a match it looks at `env.deviceRegistered`. These are
all game-supplied values. A green strip cannot establish freshness, successful
device registration or support for every field. This number is separate
from the Remix API version checked in `remixapi_InitializeLibrary`.

**Protocol is at 18** (3 = overlay and warp,
4 = clock, 5 = per-blade grass, 6 = controls,
7 = effect lights and HD texture readouts shared this number,
8 = effect light exclusion readout,
9 = `effectLightDerivedReach` retired at 14,
10 = `lanternInfiniteOil`, 11 = `effectLightMassExponent`,
13 = `perBladeFlowers` plus `colpatPrev` and `colpatBlend` and the
`bgWaterAlpha` / `bgAuxAlpha` / `bgFakeFogAlpha` and `roomLights*` readouts,
14 = effect light reach and radius scales plus authored colour and radius
and lantern settings with `effLightsAuthored` and `effLightsClasses`,
15 = `effectLightSparks` and `effLightsSparks`,
16 = `modsRunning` / `modCount` / `modList` and `modsEnabled`,
17 = removal of the local light mirror and intended star billboard control,
18 = `hideVrkumo` separate from `hideVrbox`).

Keep the registry above in its machine-readable form. Its older milestones
record the intended protocol history. Compare the actual field sets before
merging. For incompatible changes coordinate a new number on both sides,
check outstanding branches for collisions and update the registry with
`kRequiredProtocol`. A matching number alone cannot identify a partial merge.

**Keep 12 reserved.** At `75f84e99` on `main`, the six sky colours are
`Vector3` and three extra floats carry `kasumiInnerAlpha`,
`kasumiOuterAlpha` and `kumoAlpha`. At `b9a32e44` on `Fixed-Function-dev`
those floats are absent. Even the manual haze controls stop at the shader
arguments in this checkout. See [the sky audit](DusklightAtmosphere.md#2-sky-actors-and-haze).

## 1. Read and write options

All names in this guide use the `rtx.dusklight.` prefix. Start with
`src/dxvk/rtx_render/rtx_dusklight_{game,env}.h` for the declared types,
defaults and flags. Check each consuming method too. The generated
`RtxOptions.md` is incomplete at this revision.

| Direction | Interface | Fields |
| :-- | :-- | :-- |
| Game reads DLL settings | C export `getRtxOptionValue` | `game.*`, `warp.*`, `bind.*`, `uiActive` |
| Game publishes state | `remixapi_Interface.SetConfigVariable` | `env.*`, including connection status, readouts and lists |

**Read.** See `rtx_option_manager.{h,cpp}` for the exported function.

```cpp
uint32_t getRtxOptionValue(const char* key, char* outValue, uint32_t valueSize);
```

The getter locks the option update mutex and serialises the resolved value.
A null, empty or unknown key returns zero. Otherwise it returns the required
byte count **including the terminating NUL**. A null or undersized buffer
receives no copy. Retry if the size grows between query and read. A resolved
Boolean serialises as `True` or `False`. Handle missing keys explicitly in
the new bridge. The fallback policy of the deleted game cannot be checked.

**Write.** Obtain the interface via `remixapi_InitializeLibrary` as declared
in `public/include/remix/remix_c.h`. Device registration has its own callback.
In `rtx_remix_api.cpp`, `remixapi_SetConfigVariable` takes the API mutex,
rejects null/empty keys and null values with `INVALID_ARGUMENTS`, and returns
`GENERAL_FAILURE` for unknown keys. A known key returns `SUCCESS` after
calling `readOption`. This does **not** acknowledge parsing or application.
A null layer causes an early return. Verify initialisation and read back
representative values, including a change to an existing value.

### 1.1 Timing and encoding

- UI controls call `setDeferred`. `rtx_context.cpp` invokes
  `RtxOptionManager::applyPendingValues`. No fixed round-trip latency,
  delta cache, reconnect policy or atomic multi-key update is established.
  On reconnect publish a full snapshot before signalling readiness.
- Use `NoSave` for one-shot request counters. Latch the first observed value
  without acting and trigger on change. Pair each request with validated
  payload data. Test rapid edits, reconnects and repeated identical values.
- `Config::parseOptionValue` in `src/util/config/config.cpp` rejects an
  empty string for string options. A successful setter return cannot confirm
  a clear. `splitPipes` keeps empty fields in nonempty lists and provides
  no escape syntax. Reserve delimiters in labels and IDs. The Mods sentinel
  `-` is special only where explicitly handled.

### 1.2 Persistence

The overlay scopes `RtxOptionLayerTarget` to `RtxOptionEditTarget::User`.
These are the actual destinations in `RtxOptionImpl::getTargetLayer` and
`readOption`, with layer creation in `rtx_option_layer.cpp`.

| Operation | Destination |
| :-- | :-- |
| Ordinary overlay edit | `getRtxConfLayer()` |
| Overlay edit with `UserSetting` | `getUserLayer()` (user.conf) |
| Overlay edit with `NoSave` | Derived layer |
| API setter | Explicit `getUserLayer()` passed to `readOption` |

`writeOption` skips `NoSave`. That flag alone does not block configuration
input. The overlay's Save and Discard buttons operate on the **whole**
`rtx.conf` layer, including unrelated changes. `serializeCustomConfig`
sorts the regular and Dusklight groups separately.

## 2. Windows and input

The default bindings are F1 for Dusklight and Alt+X for Remix.
`ImGUI::update` can draw the two independently. It publishes
`uiActive = (showUI != None || m_dusklightWindowOpen) && blockGameInput`
via a deferred edit. `blockGameInput` defaults on. The separate
`rtx.blockInputToGameInUI` path sends `UWM_REMIX_UIACTIVE_MSG` over
`BridgeMessageChannel`. A direct x64 integration needs an input consumer.

Dusklight's `src/dusk/ui/input.cpp` already has `sync_input_block` and
`release_input_block` with cached state for visible documents. Combine
blocking reasons in one owner so closing either UI cannot unblock the other.
In Aurora's `lib/dolphin/pad/pad.cpp`, `PADBlockInput` neutralises
`PADRead`. On unblock, held buttons and triggers are suppressed until
release. Sticks lack that suppression and virtual input can be merged
afterwards. `PADGetNativeButtonPressed` reads SDL directly. The game's
`src/dusk/ui/controller_config.cpp` also polls native input and the SDL
keyboard. Recheck capture, release and focus with both menus open.

## 3. Window and round trips

`showDusklightOverlay` draws the window with a status strip, Save/Discard,
master switches and alerts. The tabs are Go, Lights, Sky, Surfaces, Scene,
Input, Mods and Readouts. The upstream Effect Light controls and
`game.effectLight*` have separate consumers. See the
[rebase guide](DusklightRebase.md) for the runtime hooks.

### Two round-trip contracts, one shape

The DLL presents lists supplied by the game. The bridge must validate and
resolve selections against the same list generation before acting.

| Control | What the DLL sends or consumes | Pinned game reference |
| :-- | :-- | :-- |
| Warp | `env.warpRegions`, `env.warpMaps`, `env.warpRooms`, `env.warpPoints`, `warp.regionIndex`, `warp.mapIndex`, `warp.roomIndex`, `warp.pointIndex`, `warp.layer`, `warp.commit` | `src/dusk/ui/warp.cpp` clamps and validates `gameRegions`, then calls `dComIfGp_setNextStage(map.mapFile, room.roomPoints[state.pointIdx], room.roomNo, state.layer)`. List indices are distinct from room and spawn IDs. |
| Input | `bind.port` (0–3), `bind.actionIndex`, `bind.captureCommit` and `bind.clearCommit`, plus aligned `env.bindActions` and `env.bindButtons` | Use `controller_config.cpp` as a reference. Conflict handling, cancellation and capture while blocked still need integration tests. |
| Clock | `game.timeOfDay` plus `game.timeCommit`, `game.freezeTime`, `env.daytime` | `dScnKy_env_light_c::setDaytime` in both copies of `src/d/d_kankyo.cpp` wraps a 360-degree day. The six UI presets match debug values 90, 105, 165, 255, 285 and 345 degrees. |

Warp layer `-1` lets the game select a layer. Zero is explicit. Both
copies of `src/d/d_com_inf_game.cpp` fold values at least 15 to `-1`.
The DLL clamps to [−1, 14]. Its clock slider follows game time while idle
and uses a local incrementing request counter so repeated edits can be
queued without rereading a deferred value.

### Mods

`showDusklightModsTab` checks `env.enable`, `env.modsRunning` and positive
`env.modCount`. The expected `env.modList` format is semicolon-separated
records of `id|name|native|active|failed`. The parser needs at least ID and
name, and tests flags against `1`. The request `game.modsEnabled` is a
pipe-separated ID list or `-` for none, flagged `NoSave`. For example,
the inventory record `id1|Name|none|1|0` describes an active entry
without a load failure.

**The panel's “always off” startup message does not describe v2.0.3.**
In `src/dusk/mods/loader/loader.cpp` each enabled ConfigVar defaults true.
The loader checks configuration, failures and dependencies.
`request_enable` and `request_disable` change the ConfigVar. Test with
existing settings and a disabled provider before adopting a session policy.

## 4. Maintaining the window

The bundled `src/dxvk/imgui/imgui.h` identifies itself as 1.88 WIP.
Use the existing separator and header helpers. Keep disabled controls
inside expandable sections so their explanations remain reachable.
Avoid duplicate widgets for one option in the same ID scope. Preserve the
edit target when moving controls and verify Save, Discard and restart.
Check UI text against the consuming code before trusting a status claim.
