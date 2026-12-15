# D3D9 draw diagnostics

Use this to test what Remix received and how the D3D9 front end prepared it. A successful conversion still needs downstream checks for geometry hashes, scene inclusion, replacement and visibility. Use [visible-set dumps](AgenticRemix.md) and scene captures for those checks.

## Build and isolate

The Meson option `enable_draw_diagnostics` defaults to **false**. Ordinary builds omit the source, call sites, thread-local storage, counters, configuration and output. An environment variable cannot enable them. Keep performance measurements on that build.

For a diagnostic DLL use a separate configured Windows x64 D3D9 build tree. In a developer shell at the runtime root, substitute your build directory for `$build`. For a fresh setup add the same option to the usual setup command.

```powershell
meson setup --reconfigure $build -Denable_draw_diagnostics=true
ninja -C $build src/d3d9/d3d9.dll
```

This target assumes a direct runtime build without the shim. Deploy the rebuilt DLL with its matching dependencies in an isolated test directory. Verify the loaded DLL. Even with no capture requested this **instrumented** build does extra work. Writing is synchronous and can change frame pacing.

## Run a bounded capture

In a disposable PowerShell session set `$exe` to the absolute game executable and `$gameArgs` to an argument array. Choose an interval that reaches the scene. These example assertions suit a textured 3D scene. A menu can legitimately have no converted draws.

```powershell
$trace = Join-Path $env:TEMP ("draws-" + [guid]::NewGuid() + ".jsonl")
$env:RTX_DRAW_DIAGNOSTICS_FILE = $trace
$env:RTX_DRAW_DIAGNOSTICS_START_FRAME = '120'
$env:RTX_DRAW_DIAGNOSTICS_FRAME_COUNT = '3'
Push-Location (Split-Path $exe)
try {
    & $exe @gameArgs | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Target failed" }
} finally {
    Pop-Location
    Remove-Item Env:RTX_DRAW_DIAGNOSTICS_FILE, Env:RTX_DRAW_DIAGNOSTICS_START_FRAME, Env:RTX_DRAW_DIAGNOSTICS_FRAME_COUNT
}
python scripts-common/check_draw_diagnostics.py $trace --start 120 --count 3 --require converted --forbid vertex_buffer_range --forbid missing_texture_hash
if ($LASTEXITCODE -ne 0) { throw "Unexpected draw capture" }
```

- The file path is required. Create its parent directory first. Use a fresh path per process. The first matching draw truncates the file. An empty window can leave an old file untouched.
- Start defaults to 0 and count to 1. Both are unsigned 32-bit decimal integers. Zero count disables output. Invalid settings or failed writes log a warning. Launch a fresh process to change settings.
- The frame counter follows each device's `D3D9Rtx::EndFrame`. A matching frame flushes at that boundary. Stop the game cleanly and wait for exit before checking. A capture cannot prove that the last draw of the last frame was written if a process died early.
- The checker expects every requested frame to contain draws on the chosen device (`--device 0` by default). It rejects malformed JSON, missing frames, duplicate or skipped draw numbers and decreasing frame numbers. Each repeatable `--require` must occur at least once in the window. Each `--forbid` must be absent. It prints counts as JSON for CI.

## Read a record

One line per call to DrawPrimitive, DrawIndexedPrimitive or either UP variant. Use `(device, frame, draw)` as a session-local zero-based key. `rtxDraw` is Remix's own classifier index and can be null. Neither key is a persistent asset identity.

| disposition | Meaning |
| --- | --- |
| converted | Preparation set CommitToRayTracing. The original draw can also run. |
| rasterized | Preserve the original call without committing geometry. Check for disabled conversion or a target restriction. |
| ignored | Preparation discarded the draw. Check the reason and bound state. |
| ui_trigger | The UI heuristic requested injection. Check for world draws after this boundary. |
| post_injection | The ordinary path was already past injection. Check originalDraw to distinguish preservation and suppression. |
| rejected | No vertex declaration or zero primitives. These early exits lack geometry arguments. |

`reason` records the decision branch. `prepareFlags` and `originalDraw` describe requested work before execution. Primitive and render state values use D3D9 enums. Inspect viewport, target size, positionT, shaders, depth, culling, stencil, write mask, alpha, blending and texture factor. Geometry arguments include stride and primitive count. `vertexCount` is populated during conversion and can be zero if that step was never reached.

Compare `boundTextures` with `selectedTextures` in material-slot order. A bound sampler can be unused or excluded. Hashes are hexadecimal strings with 16 digits. Descriptor hashes describe resource properties and can be shared by different images. Keep them separate from image content hashes. This trace does not wait on asynchronous geometry hashing.

## Maintenance

After a merge inspect all four device entries, early exits, both preparation routes, texture selection, UI decisions and EndFrame. Build with the option both ways. In the RTX unit-test tree enable the same option, build `tests/rtx/unit/test_draw_diagnostics.exe` and run `meson test -C $tests --no-rebuild test_draw_diagnostics test_draw_capture`. These cover range handling, record formatting and capture validation. Test a real capture with conversion on and off and a known UI boundary. Verify the regular build produces no trace under the same environment.
