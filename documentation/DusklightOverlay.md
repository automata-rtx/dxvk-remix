# Dusklight overlay and game interface

**The runtime implements the window and the option interface.** Neither
the [pinned game nor Aurora](DusklightRebase.md#reconstruction-baseline)
implements the other end. Treat UI descriptions of reconnects, automatic
mod disabling and input capture as intended behaviour.
The paths below refer to the DLL unless a game or Aurora path is named.

## Protocol registry

`ImGUI::showDusklightStatusStrip` in `src/dxvk/imgui/dxvk_imgui.cpp` checks
`env.enable` first, then compares `env.protocol` to `kRequiredProtocol` in
both directions. On a match it looks at `env.deviceRegistered`. These are
all game-supplied values. A green strip cannot establish freshness, successful
device registration or support for every field. This number is separate
from the Remix API version checked in `remixapi_InitializeLibrary`.

**Protocol is at 18** (3 = overlay and warp, 4 = clock, 5 = per-blade grass,
6 = controls, 7 = effect lights and HD texture readouts, 8 = effect exclusions,
9 = `effectLightDerivedReach` retired at 14, 10 = infinite oil, 11 = mass exponent,
13 = flowers plus pattern / water / auxiliary / fake fog / room light readouts,
14 = reach and radius scales plus authored lights and lantern settings,
15 = sparks, 16 = mods, 17 = mirror removal and star control,
18 = `hideVrkumo` independent of `hideVrbox`).

Keep this registry machine-readable. Coordinate incompatible changes across
both producers and consumers, check outstanding branches for collisions and
update `kRequiredProtocol`. **Keep 12 reserved** for the divergent haze
fields on `main`. See [the sky audit](DusklightAtmosphere.md#2-sky-actors-and-haze).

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
Boolean serialises as `True` or `False`. Handle missing keys explicitly.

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
- If caching sent values, scope the cache to a connection and the exact
  serialised value. Invalidate it on device or DLL replacement. Retry failed
  writes and verify a sample after reset. Test reconnecting to a fresh DLL
  while the clock is frozen. A value unchanged in the game may be missing
  in the new session. Log missing keys once and distinguish a local fallback
  from a successfully read zero. Never replay a stale one-shot request.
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
keyboard. After `PADRead`, `JUTGamePad.cpp` calls `updateActionBindings`.
In `src/dusk/action_bindings.cpp` this can still read SDL and virtual
actions. Gate gameplay there too, while keeping capture available. Check
the exact invalid sentinel before decoding negative mouse bindings. Test
held inputs on release and focus changes with both menus open.

## 3. Window and round trips

`showDusklightOverlay` draws the window with a status strip, Save/Discard,
master switches and alerts. The tabs are Go, Lights, Sky, Surfaces, Scene,
Input, Mods and Readouts. The upstream Effect Light controls and
[`game.effectLight*`](DusklightLighting.md#submission-checks) have separate
consumers. See the [rebase guide](DusklightRebase.md) for the runtime hooks.

### Two round-trip contracts, one shape

Warp and rebinding both use game-supplied lists. Resolve selections
against the same list generation before acting. The clock uses the same
request counter pattern with a scalar value.

| Control | What the DLL sends or consumes | Pinned game reference |
| :-- | :-- | :-- |
| Warp | `env.warpStage` (resolved file), `env.warpRegions`, `env.warpMaps`, `env.warpRooms`, `env.warpPoints`, `warp.regionIndex`, `warp.mapIndex`, `warp.roomIndex`, `warp.pointIndex`, `warp.layer`, `warp.commit` | `src/dusk/ui/warp.cpp` clamps and validates `gameRegions`, then calls `dComIfGp_setNextStage(map.mapFile, room.roomPoints[state.pointIdx], room.roomNo, state.layer)`. List indices are distinct from room and spawn IDs. |
| Input | `bind.port` (0–3), `bind.actionIndex`, `bind.captureCommit` and `bind.clearCommit`, plus aligned `env.bindActions` and `env.bindButtons` | Use `controller_config.cpp` as a reference. Conflict handling, cancellation and capture while blocked still need integration tests. |
| Clock | `game.timeOfDay` plus `game.timeCommit`, `game.freezeTime`, `env.daytime` | `dScnKy_env_light_c::setDaytime` in both copies of `src/d/d_kankyo.cpp` wraps a 360-degree day. The six UI presets match debug values 90, 105, 165, 255, 285 and 345 degrees. |

**Binding order and capture.** `src/dusk/action_bindings.h` defines an
unordered map. Publish an explicit ordered action list and use it for both
labels and index resolution. Publish `env.bindKeyboard` for the selected
port, `env.bindCapturing` during capture and `env.bindStatus` for the result.
In `controller_config.cpp` capture waits for neutral. Escape or reselecting
the same action button clears the binding. The overlay tooltip promises
displacement of a conflicting binding. The port's action assignment path
does not implement that policy. Test conflicts on the same and different
ports before promising displacement.

**Warp.** Test an immediate Warp after a region change. The button checks only for
nonempty map, room and point lists. A stale list can still pass.
Warp layer `-1` lets the game select a layer. Zero is explicit. Both
copies of `src/d/d_com_inf_game.cpp` fold values at least 15 to `-1`.
The DLL clamps to [−1, 14].

**Clock.** `setDaytime` reads the saved clock before checking `using_time_control_tag`
and clears the tag on exit. A freeze using this hook must request it on
each update. Preserve competing requests and check other clock writers
such as `d_a_kytag11.cpp`. A minute equals 0.25°. Keep display rounding
out of the simulation and celestial feed. The slider follows time while idle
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

_[History cleanup](history/README.md) removed or replaced 33 lines from `bb4947d4`._
