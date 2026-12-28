# Riftline Engine

A C++20 engine for Windows x64 games with native OpenXR, a desktop renderer and automated headset simulation. [Black Tide](https://github.com/jfbobier/riftline-black-tide) is the first game built on Riftline.

**[Watch Black Tide gameplay on YouTube](https://youtu.be/u6DBoWiZygs)** · [Engine architecture](engine/README.md) · [OpenXR test harness](engine/harness/README.md) · [MIT license](LICENSE) · [Dependencies](THIRD-PARTY.md)

## Radiance rendering

[Download the standalone Radiance engine archive](https://github.com/jfbobier/riftline-black-tide/releases/download/v0.5.0/Riftline-Engine-Radiance.zip) · [Black Tide v0.5.0](https://github.com/jfbobier/riftline-black-tide/releases/tag/v0.5.0)

Compiled shaders are cached per GPU driver and rechecked on startup. The [Radiance guide](engine/RADIANCE.md) covers the Shader Model 5 passes, resource bindings, laptop budgets and coefficient packer. A native OpenXR client can supply `stereoViews` to process two views together. Devices without vertex-stage render-target array indexing keep the separate eye path.

Riftline uses the fitted coefficients from [selfshadow/ltc_code](https://github.com/selfshadow/ltc_code) for rectangular lights. Credit goes to Eric Heitz, Jonathan Dupuy, Stephen Hill and David Neubelt for [Real-Time Polygonal-Light Shading with Linearly Transformed Cosines](https://eheitzresearch.wordpress.com/415-2/), ACM Transactions on Graphics (Proceedings of ACM SIGGRAPH 2016) 35(4), 2016.

The other six implementations are original Riftline code informed by [Filament](https://github.com/google/filament) for GGX filtering, [MJP’s Shadows](https://github.com/TheRealMJP/Shadows) for stable cascades, [UnrealEngineSkyAtmosphere](https://github.com/sebh/UnrealEngineSkyAtmosphere) for sky scattering, [Wicked Engine](https://github.com/turanszkij/WickedEngine) for rain and particles, [Intel XeGTAO](https://github.com/GameTechDev/XeGTAO) for horizon integration and [StereoKit](https://github.com/StereoKit/StereoKit) for instanced stereo. See the [implementation notes](engine/RADIANCE.md) and [upstream notices](engine/vendor/radiance).

## Convert photogrammetry for VR

[The standalone scenery pipeline](engine/SCANS.md) takes static GLB scans and a JSON catalog. It bakes reprojected materials, three levels of geometry and optional skyline silhouettes. The C++ helper selects one representation per object for both eyes. No game checkout or headset is required to author scenery.

## Test without a headset

Extract the full repository, open PowerShell in the root and run

```powershell
.\engine\harness\Verify.ps1
```

The prebuilt Windows x64 probe renders to both eyes, moves the simulated head and checks the tracked controller and trigger. The runner exercises Direct3D 11 and the experimental Direct3D 12 path with Khronos validation. Each run writes stereo captures, logs and a JSON report to `xr-capture`. It leaves the system OpenXR runtime unchanged.

The [harness directory](engine/harness/) includes the simulator source, binaries and controller scenarios. It runs offline on a Direct3D-capable Windows PC. The game, a headset and Python are optional.

## Build from source

Use Visual Studio C++ Build Tools, a Windows SDK, CMake and Ninja. The build uses vendored source dependencies.

```powershell
.\build.cmd engine-check
.\build.cmd xr-harness
```

The first command builds the standalone engine and runs its simulation checks. The second rebuilds the probe and simulator. The [engine guide](engine/README.md) covers integration, frame ownership and the two worker threads used for character decisions and animation.

## Engine features

- Native OpenXR swapchains, predicted poses, controller input, haptics and optional per-eye visibility masks
- Direct3D 11 rendering and optional Direct3D 12 presentation through D3D11On12
- Jolt rigid bodies and constraints, Recast and Detour navigation, and RVO2 crowd avoidance
- ozz-animation sampling and blending, leg placement, arm IK, gaze limits and directional audio filters
- [Clustered lighting, reflection probes, roughness filtering, colored bounce light and impact decals](engine/GODOT.md)

For a working example of level generation, inspection and scripted playtesting, see [Black Tide’s command-line authoring tools](https://github.com/jfbobier/riftline-black-tide/tree/main/games/black-tide).

## Godot credits

Thanks to the [Godot Engine](https://godotengine.org/) contributors, Juan Linietsky and Ariel Manzur for the MIT-licensed rendering, OpenXR and animation references. See [implementation notes and upstream source links](engine/GODOT.md) and the [Godot MIT license](engine/Godot-LICENSE.txt).
