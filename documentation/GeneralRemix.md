# General runtime changes

The integration branch starts at NVIDIA `99ef3236` with Remix API 0.7.1. The older runtime is preserved at `b9a32e44`. Use the current public headers and runtime together. The bridge, DLSS preset selection, experimental GPU-resident scene and API table follow upstream.

## Exposure and tone mapping

The default exposure mode remains Median. Center weighting changes the number of votes a pixel contributes. It leaves the pixel's luminance unchanged. All modes exclude black from the metered population, hold the previous exposure when there is no usable sample and receive camera cuts on the ordinary and DLSS Neural Rendering paths.

| Option | Values | Default |
| --- | --- | --- |
| `rtx.autoExposure.exposureAverageMode` | 0 Mean, 1 Median, 2 Trimmed | 1 |
| `rtx.tonemap.tonemapOperator` | 0 Dynamic curve, 1 Dynamic curve then ACES, 2 Dynamic curve then AgX, 3 GT7 on the exposed scene | 0 |
| `rtx.localtonemap.tonemapOperator` | 0 No final operator, 1 ACES, 2 AgX, 3 GT7 | 1 |

Trimmed mode covers −12 to +14 EV100. By default it averages the middle 70% of weighted log luminance from the 25th through the 95th percentile, including partial bins. Open **Exposure Readout** to see the metered range, target, adaptation and multiplier. The panel skips samples while a readback is pending. Set `rtx.autoExposure.adaptationStrength` to 0 for 1× exposure in this mode. Mean and Median retain the configurable EV range and speed.

Local exposure fusion and guided upsampling use the same luminance function. Local mode 0 still measures with ACES. Operator look and saturation settings affect the final image. The neural fast and inverse passes retain their original transforms. See [the generated options](../RtxOptions.md) for controls and legacy `finalizeWithACES` migration.

## Projected D3D9 textures

For 2D sampling with `D3DTTFF_PROJECTED`, COUNT3 supplies Q from Z and COUNT4 from W. The shader interpolates numerator and Q before division and uses the quotient rule for the local tangent and gradient basis. A near-zero interpolated Q returns zero coordinates. A matrix with an entirely zero divisor row falls back to affine mapping. The path retains Remix's existing two-component vertex UV input and camera-space position and normal generation. It does not add cubemap sampling, new vertex formats or one-dimensional projection. Projected surfaces skip opacity micromap baking.

The packed GPU surface stays at 256 bytes. Texture flags 24–26 encode the divisor's omitted coefficient, with zero reserved for affine mapping. The CPU normalizes all three rows by the largest-magnitude divisor coefficient and stores the three remaining coefficients in `data15.xyz`. The shader reconstructs the unit coefficient and reports an invalid bounds buffer for projected surfaces. Eye data and explicit UV bounds take precedence. Clip planes and the material index in `data15.w` stay intact. Check both `surface_shared.h` and `RtSurface::writeGPUData` before assigning new bits.

## API assets and capture

- The ordinary API mesh path hashes positions and UVs separately. The descriptor includes counts, layout, UVs, enabled bounds, normals, color and active skinning tuples. The index hash covers index order. Padding, addresses and unused bounds do not contribute. Expect asset IDs to change from the old counter-based implementation. Runtime mesh handles still identify allocations. GPU-resident geometry retains its allocation identifiers.
- External submeshes check replacement materials by their own source hash. A missing material falls back to the draw's initial hash. The upstream external mesh capture exclusion remains in place.
- Light history uses upstream stable identities. A previous slot outside the previous buffer is unmapped in both directions. Capture reads valid current slots after light preparation, covering drawn API lights and retained scene lights. The capture key follows the identity through motion within a session.
- The exporter supports sphere and distant lights. Sphere transforms are sampled, but radiance, radius, shaping parameters and distant direction are initialized on first appearance. First and last times cannot represent gaps in visibility. Check multi-frame exports before relying on animated lighting.

## Configuration and verification

Configuration files serialize matching keys in lexical order. In-process x64 clients can resolve the separate C export `uint32_t getRtxOptionValue(const char* key, char* outValue, uint32_t valueSize)`. Pass a null buffer to query the size including NUL. Unknown keys return 0. An undersized buffer is untouched. Retry if the resolved value grew between calls.

With the repository build tools on PATH, run from the project root in PowerShell.

```powershell
./build_dxvk.ps1 -BuildFlavour release -BuildSubDir _CompUnitTest_x64 -Backend ninja -EnableTracy false -SkipApics $true -InstallTags unit
meson test -C _CompUnitTest_x64 --no-rebuild -j 1
```

`test_texture_transform` checks the packed bytes, including upstream field coexistence. `test_texture_projection` runs the Slang helper on the CPU with varying and singular divisors. `test_remix_mesh` checks hash inputs. `test_rtx_option` checks filtered output and buffer sizing. Regenerate `RtxOptions.md` from the documentation test after changing options. GPU fixtures that create their own device must finish background work through `TestDeviceCleanup` before process exit. Allow extra time for cold shader caches. The default suite does not establish visual parity, capture fidelity or frame cost.
