# Radiance rendering in Riftline

The renderer uses Shader Model 5.0, on Direct3D 11, [native Direct3D 12](PERFORMANCE.md) and the D3D11On12 compatibility path. All seven effects run without ray tracing, mesh shaders or a vendor SDK. The [Black Tide renderer](https://github.com/jfbobier/riftline-black-tide/blob/main/games/black-tide/src/render.hpp) shows the order of operations.

## Frame sequence

1. Before allocating eye targets, query `radiance::layered`. Pass the result into `radiance::compile`. Shaders include [radbase.hlsli](include/rift/radbase.hlsli) after the camera block, sun basis and clamp sampler. Camera tangents are ordered left, right, down, up.
2. Supply [Environment](include/rift/radiance.hpp) with `vendor/radiance/ltc.bin`. Run `Lighting::fit` once per head pose and `Environment::begin` once per frame. Update `split`, call `apply` and render each sun layer independently. Depth comparison uses the same light basis and world-space texel size on both eyes.
3. Static HDR probe captures exclude moving geometry. Give [ProbeBank](include/rift/focus_gpu.hpp) the [compute shader](include/rift/radiance.hlsl) at initialization. After each sixth face the filter copies mip zero to a scratch cube, builds a source mip chain and samples GGX half vectors using a Hammersley sequence. Only lower mips of that probe are overwritten. The hardware mip chain remains available for comparisons.
4. Render static shelter depth from above when the environment changes. [Weather](include/rift/weather.hpp) consumes a list of spark origins, ages, launch velocities and floor heights. Run the [compute shader](include/rift/weather.hlsli) once. Draw additive streaks and surface rings against opaque depth with depth writes off. The sample rain volume is 24 × 90 metres with a single top surface at each horizontal location. Sparks bounce once against the supplied ground height.
5. If the renderer exposes `stereoViews`, [vr.hpp](include/rift/vr.hpp) provides both eye poses and masks before image acquisition. Use the union of the two visible sets. Draw masks to individual depth slices, then instance the opaque passes, sky, weapons, reflections and particles into two slices. Each instance writes its own render target array index. On devices without that vertex shader capability, render each eye separately. Post-processing and OpenXR swapchain submission always run per eye.
6. [Horizon visibility](include/rift/horizon.hlsli) reconstructs metric view positions from that eye’s depth. A half-resolution RG texture holds visibility and linear depth. Four depth-weighted taps reconstruct the result before bloom composition. The method has no temporal history. Like other screen-space methods it cannot see hidden geometry.

## Black Tide budgets

| Work | Normal | Laptop / Performance |
| --- | --- | --- |
| Directional shadows | Three 1792² layers, half extents 6, 16 and 42 m | Two 1024² layers, half extents 9 and 38 m |
| Clustered light slots per surface | 8 | 4 |
| Six HDR probes | 128² faces, 48 samples per filtered texel | 64² faces, 16 samples |
| Upper city / market drops | 1600 / 3200 | 520 / 1100 |
| Occlusion slices × steps per side | 4 × 4 | 2 × 3 |
| Market spot shadows and planar reflections | Enabled | Skipped |

[Shadows](include/rift/shadows.hlsli) use overlapping head-centred orthographic maps snapped in light space. The high-quality pass estimates blocker distance for wider penumbrae. Up to 40 emissive rectangles enter the clustered grid. The upper city uses a 128 × 48 single-scattering table refreshed on changes in solar elevation and a distance-dependent atmospheric tint. The market and wreck keep their authored skies. This is a reduced model of atmospheric scattering.

The camera block uses b0. The [Radiance settings](include/rift/radiance.hpp) use b3. Texture slots t20 through t22 hold the two LTC tables and sky. The particle pass uses t23 through t25 and u0. Horizon visibility uses t26. The independent specular filter uses CS b0, t0, s0 and u0. Unbind a view before using the same subresource as a target.

## Shader cache

[ShaderCache](include/rift/shader_cache.hpp) stores compiled DXBC under `%LOCALAPPDATA%\Riftline\Shaders`. The graphics device queries the selected [DXGI adapter’s driver version](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-idxgiadapter-checkinterfacesupport) at startup. The cache checks the GPU model and revision, driver, feature level, graphics path, compiler DLL stamp, preprocessing output including nested includes, entry point, profile, optimization flags and stereo variant. Cache entries have a bounded length and SHA-256 integrity checks. Writers use a temporary file and atomic replacement.

A driver change causes a miss on first use of each affected variant. Missing or damaged entries are rebuilt individually. If the driver query or storage is unavailable the engine compiles from source. Pass `RIFTLINE_SHADER_CACHE` in the process environment to isolate a test directory. The cache belongs to the local machine and is excluded from packages. Driver-native code is still managed by the graphics stack. The timings in the shader cache log cover bytecode loading and compilation, excluding GPU object creation and game assets.

## Credits and reproducibility

Riftline uses the fitted coefficients from [selfshadow/ltc_code](https://github.com/selfshadow/ltc_code) for rectangular lights. Credit goes to Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt for [Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/), ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.

The other six implementations are original Riftline code informed by [Filament](https://github.com/google/filament) for GGX filtering, [MJP’s Shadows](https://github.com/TheRealMJP/Shadows) for stable cascades, [UnrealEngineSkyAtmosphere](https://github.com/sebh/UnrealEngineSkyAtmosphere) for sky scattering, [Wicked Engine](https://github.com/turanszkij/WickedEngine) for rain and particles, [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) for horizon integration and [StereoKit](https://github.com/StereoKit/StereoKit) for instanced stereo. The [upstream notices](vendor/radiance) accompany these references.

The original code is MIT licensed. The [LTC notice](vendor/radiance/ltc-LICENSE.txt) covers the upstream data and accompanies binary distributions. To reproduce the two little-endian 64 × 64 RGBA32F tables, download the pinned [ltc.js](https://github.com/selfshadow/ltc_code/blob/31e5e96b54f98f33098f8503003119ba2231a1c6/fit/results/ltc.js) as raw bytes and run `python3 engine/tools/pack-ltc.py path/to/ltc.js`. The tool checks SHA-256 before packing. The expected output digest is `8e897cb72bfa6a20f7737d21bc9e9d6d47bb1405c2cb067aabe4b02a8ba68263`. Python is only needed to repack the tables.
